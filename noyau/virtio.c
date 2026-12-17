/**
 * @file virtio.c
 *
 * WARNING : on utilise ici en fait les spécifications v0.9.5,
 * qualifiées de "legacy" dans la v1.0. J'utiliserai autant que
 * possible des macros/variables du genre VIRTIO_HIST... pour faire la
 * différence chaque fois que possible. Attention !! Il y a des
 * petites différences entre la v0.9.5 et la version dite legacy dans
 * la v1 !! Apparemment une typo dans la v1 sur l'ordre des champs de
 * contrôle ...
 *
 * Sources intéressantes 
 *   [1] http://docs.oasis-open.org/virtio/virtio/v1.0/csprd01/virtio-v1.0-csprd01.html 
 *   [2] https://www.redhat.com/en/blog/virtqueues-and-virtio-ring-how-data-travels    
 *   [3] http://ozlabs.org/~rusty/virtio-spec/virtio-0.9.5.pdf
 */

#include <manux/virtio.h>
#include <manux/intel-8259a.h>
#include <manux/debug.h>
#include <manux/memoire.h> // allouerPages
#include <manux/string.h>  // memcpy
#include <manux/i386.h>    // barriereMemoire
#include <manux/errno.h>
#include <manux/kmalloc.h>
#include <manux/io.h>      // outb

static int nbFournis =0;
static int nbAcceptes =0;
static int nbRendus =0;

#define min(a, b) (((a)<(b))?(a):(b))
#define max(a, b) (((a)>(b))?(a):(b))

#ifdef MANUX_VIRTIO_AUDIT
/**
 * @brief Affichage de l état d'une file, à des fins de debug
 */
void virtioAfficherFile(VirtioFileVirtuelle * fv)
{
   printk("[7] File 0x%x (lg %d nxt %d), used_idx= %d, disp_idx=%d free_idx=%d (f=%d/a=%d/r=%d)\n",
	  fv,
	  fv->taille,
	  fv->prochainDescripteur,
	  fv->buffersUtilises->indice,
	  fv->buffersDisponibles->indice,
	  fv->nbDescripteursLibres,
	  nbFournis, nbAcceptes, nbRendus
	  );

   printk("[7] Desc [@/l f n] : [%llx %ld %d %d][%llx %ld %d %d][%llx %ld %d %d]\n",
		fv->tableDescripteurs[0].adresse,
		fv->tableDescripteurs[0].longueur,
		fv->tableDescripteurs[0].flags,
		fv->tableDescripteurs[0].suivant,
	  
		fv->tableDescripteurs[1].adresse,
		fv->tableDescripteurs[1].longueur,
		fv->tableDescripteurs[1].flags,
		fv->tableDescripteurs[1].suivant,
	  
		fv->tableDescripteurs[2].adresse,
		fv->tableDescripteurs[2].longueur,
		fv->tableDescripteurs[2].flags,
		fv->tableDescripteurs[2].suivant
		);
   printk("[7] Used fl 0x%x, idx %d (i/l) : [%d/%ld][%d/%ld][%d/%ld]\n",
		fv->buffersUtilises->flags,
		fv->buffersUtilises->indice,
		fv->buffersUtilises->elementsUtilises[0].indiceBuffer,
                fv->buffersUtilises->elementsUtilises[0].longueur, 
		fv->buffersUtilises->elementsUtilises[1].indiceBuffer,
                fv->buffersUtilises->elementsUtilises[1].longueur,
		fv->buffersUtilises->elementsUtilises[2].indiceBuffer,
		fv->buffersUtilises->elementsUtilises[2].longueur
		);
   printk("[7] Dispo fl 0x%x, idx %d (i) : [%d][%d][%d]\n",
		fv->buffersDisponibles->flags,
		fv->buffersDisponibles->indice,
		fv->buffersDisponibles->indicesDesBuffer[0],
		fv->buffersDisponibles->indicesDesBuffer[1],
		fv->buffersDisponibles->indicesDesBuffer[2]
		);
}
#endif // MANUX_VIRTIO_AUDIT

/**
 * @brief Création d'une file de communication.
 *
 * D'après [3] (section 2.3), une file est constituée d'une zone
 * mémoire contigüe contenant
 *   . Une table des descripteurs de buffer (alignée sur une page)
 *   . Une structure de description des buffers disponibles
 *   . Une structure de description des buffers usagers (alignée sur
 * une page)
 *
 * On va donc calculer la taille de chacune de ces deux parties
 * (alignées sur une page).
 *
 * Les buffers sont tous définis comme libre, mais ne sont pas
 * initialisés.
 */
static
int virtioCreerFileVirtuelle(VirtioFileVirtuelle * fileVirtuelle,
                             uint16_t tailleFile,
			     VirtioPeripherique * vp, uint16_t num)
{
   uint32_t taillePartie1; // Buffers + disponibles
   uint32_t taillePartie2; // Utilisés
   uint32_t nbTotalPages;  // Combien de pages pour stocker ça ?
   char *   pointeur;      // Pour les allocations

   // La taille est fournie
   fileVirtuelle->taille = tailleFile;

   // Pour le moment, ils sont tous libres
   fileVirtuelle->nbDescripteursLibres = tailleFile;
   
   // La première partie est composée des descripteurs de buffer
   taillePartie1 = tailleFile * sizeof(VirtioDescripteurBuffer);

   // Suivis des descripteurs de buffers disponibles
   taillePartie1 += 3 * sizeof(uint16_t) + tailleFile * sizeof(uint16_t);

   // La seconde partie est composée des buffers utilisés
   taillePartie2 =  3 * sizeof(uint16_t) + tailleFile * sizeof(VirtioElementUtilise);

   // Combien faut-il de pages avec les contraintes d'alignement ?
   nbTotalPages = NB_PAGES(taillePartie1) + NB_PAGES(taillePartie2);

   // Allocation des pages nécessaires
   pointeur = allouerPages(nbTotalPages);

   // En cas d'échec, on remonte l'erreur
   if (pointeur == NULL) {
      return ENOMEM;
   }

   // La spécification insiste sur une initialisation à 0
   memset(pointeur, 0, nbTotalPages * MANUX_TAILLE_PAGE);
   
   // On peut enfin initialiser les pointeurs
   fileVirtuelle->tableDescripteurs = (VirtioDescripteurBuffer *)pointeur;

   // Les buffers disponibles sont collés derrière le dernier buffer
   fileVirtuelle->buffersDisponibles =
     (VirtioBufferDisponible *)&(fileVirtuelle->tableDescripteurs[tailleFile]);

   // Les buffers utilisés sont au début de la page suivante
   fileVirtuelle->buffersUtilises =
     (VirtioBufferUtilise*) (pointeur + NB_PAGES(taillePartie1) * MANUX_TAILLE_PAGE);

   fileVirtuelle->prochainDescripteur = 0;

   // Pour savoir où on en est des récupérations de buffer
   fileVirtuelle->dernierIndiceUtilise = 0;

   // Quelle file de quel périphérique ?
   fileVirtuelle->peripherique = vp;
   fileVirtuelle->numero = num;

   // Identification des buffers libres
   fileVirtuelle->nbBuffersLibres = 0;
   fileVirtuelle->nbDescripteursLibres = 0;
   fileVirtuelle->buffersLibres = (uint16_t *)kmalloc(fileVirtuelle->taille * sizeof(uint16_t));

   // En fait, par définition, tous les buffers sont libres pour le
   // moment
   for (int n = 0; n < fileVirtuelle->taille ; n++) {
      VirtioDescripteurBuffer * b = fileVirtuelle->tableDescripteurs + n;
      virtioFileLibererBuffer(fileVirtuelle, b);
   }
   
   printk_debug(DBG_KERNEL_VIRTIO, "%d elts, %d+%d octets, %d pages, desc=0x%x, dis=0x%x, uti=0x%x,\n",
		tailleFile,
		taillePartie1,
		taillePartie2,
		nbTotalPages,
		fileVirtuelle->tableDescripteurs,
		fileVirtuelle->buffersDisponibles,
		fileVirtuelle->buffersUtilises);

   return ESUCCES;
}

/**
 * @brief Initialisation d'un périphérique de type virtio accédé en PCI.
 *
 * L'essentiel de ce qui suit est conforme à la v0.9.5 a priori,
 * (voir [3] section 2.2.1), mais pas à la v1.0
 *
 * @param vp      pointeur sur une structure déjà allouée (ou statique)
 * @param PCINum  l'identifiant PCI
 * @param masque  les caractéristiques à *ne pas* utiliser
 * @param handler le handler du pilote de périphériques associé
 */
int virtioInitPeripheriquePCI(VirtioPeripherique *vp, int PCINum,
                              uint32_t masque, void *prive,
                              void (*handler)(void *))
{
   uint16_t adresseES;  // L'adresse d'E/S pour dialoguer avec lui
   uint16_t tailleFile; // Pour lire les tailles de files virtio
   uint8_t  etat;       // Etat du périphérique   
   int      numFile;    // Pour boucler sur les files
   
   printk_debug(DBG_KERNEL_VIRTIO, "IN\n");

   vp->prive = prive;

   // On va chercher un pointeur vers la description PCI
   vp->pciEquipement = PCIEquipementNumero(PCINum);

   // Un raccourci sur l'adresse pour alléger le code
   adresseES = vp->pciEquipement->adresseES;

   // On reset le périphérique  (1)
   outb((uint16_t)(adresseES + VIRTIO_HIST_ETAT), (uint8_t)VIRTIO_RESET);
   
   // On lui dit qu'on l'a vu (2)
   outb((uint16_t)(adresseES + VIRTIO_HIST_ETAT), (uint8_t)VIRTIO_ACKNOWLEDGE);
   
   // On lui dit qu'on va le gérer (3)
   outb((uint16_t)(adresseES + VIRTIO_HIST_ETAT), (uint16_t)VIRTIO_ACKNOWLEDGE|VIRTIO_DRIVER);

   // Lecture de ses caractéristiques (4)
   inl((uint16_t)(adresseES + VIRTIO_HIST_CAPA_EQUIP), vp->caracteristiques);

   // Un petit message de debug
   printk_debug(DBG_KERNEL_VIRTIO, "Caract : 0x%x\n",
		vp->caracteristiques);

   // C'est donc la phase de "négociation", on va supprimer ce qu'on
   // ne sait pas gérer
   masque |= VIRTIO_F_RING_EVENT_IDX
          | VIRTIO_F_RING_INDIRECT_DESC
     ;
   printk_debug(DBG_KERNEL_VIRTIO, "Masque : 0x%x\n",
		masque);
   
   // On désélectionne les caractéristiques qui ne nous intéressent pas
   vp->caracteristiques &= ~masque ;

   printk_debug(DBG_KERNEL_VIRTIO, "Caract : 0x%x\n",
		vp->caracteristiques);

   // Négociation de ces caractéristiques (5)
   outl((uint16_t)(adresseES + VIRTIO_HIST_CAPA_PILOTE), vp->caracteristiques);

   // On acte définitivement ces caractéristiques
   outb((uint16_t)(adresseES + VIRTIO_HIST_ETAT),
	(uint8_t)VIRTIO_ACKNOWLEDGE | VIRTIO_DRIVER | VIRTIO_FEATURES_OK);

   // On vérifie qu'il est OK (6)
   inb((uint16_t)(adresseES + VIRTIO_HIST_ETAT), etat);

   if ((etat & VIRTIO_FEATURES_OK) == 0) {
      printk(PRINTK_ERREUR, "Le device virtio net refuse les caract. !\n");
      return EINVAL;
   }
   printk_debug(DBG_KERNEL_VIRTIO, "Les files\n");

   // Construction des files (7) comme décrit dans [3] section 2.3
   for (numFile = 0 ; numFile < MANUX_VIRTIO_NB_MAX_FILES; numFile++) {
     //      printk_debug(DBG_KERNEL_VIRTIO, "Creation file %d : \n", numFile);

      // Lecture de la taille (1)(2)
      outw((uint16_t)(adresseES + VIRTIO_HIST_FILE_SEL), numFile);
      inw((uint16_t)(adresseES + VIRTIO_HIST_TAILLE_FILE), tailleFile);
      //      printk_debug(DBG_KERNEL_VIRTIO, "   . Taille : %d\n", tailleFile);

      if (tailleFile) {
         // Création des fameuses files (3)
         virtioCreerFileVirtuelle(&(vp->filesVirtuelles[numFile]),   
	                          tailleFile,
				  vp, numFile);
	 //         printk_debug(DBG_KERNEL_VIRTIO, "   . Creation ok\n");

         // On donne l'adresse à l'équipement (3)
         outw((uint16_t)(adresseES + VIRTIO_HIST_FILE_SEL), numFile);
         outl((uint16_t)(adresseES + VIRTIO_HIST_ADDRESS_FILE),
         ((uint32_t)vp->filesVirtuelles[numFile].tableDescripteurs)/MANUX_TAILLE_PAGE);
	 //         printk_debug(DBG_KERNEL_VIRTIO, "   . @     %d\n",
	 //		      ((uint32_t)vp->filesVirtuelles[numFile].tableDescripteurs)/MANUX_TAILLE_PAGE);
      }     
   }
   //   printk_debug(DBG_KERNEL_VIRTIO, "voila\n");
   
   // On dit au périphérique qu'on est bon, ...
   outb((uint16_t)(adresseES + VIRTIO_HIST_ETAT),
	VIRTIO_ACKNOWLEDGE
	| VIRTIO_DRIVER
	| VIRTIO_FEATURES_OK
	| VIRTIO_DRIVER_OK);

   // On interdit les interruptions sur ce périphérique
   virtioPeripheriqueInterdireInterruption(vp);
   
   // On définit le handler d'interruption
   if (i8259aAjouterHandler(vp->pciEquipement->interruption,
			handler,
			prive)){
      printk(PRINTK_CRITIQUE "Trop de handler sur l'interruption %d\n", vp->pciEquipement->interruption);
      paniqueNoyau("Pas possible");
      return ENOENT;
   }
   i8259aAutoriserIRQ(vp->pciEquipement->interruption);
   
   printk_debug(DBG_KERNEL_VIRTIO, "OUT\n");

   return ESUCCES;
}

/**
 * @brief Fourniture d'un buffer au périphérique.
 *
 * @param vp   le périphérique concerné
 * @param id   numéro de la file sur le périphérique
 * @param bu   le buffer (pointeur sur les données/la place)
 * @param lg   la taille du buffer
 * @param fl   lecture/écriture (VRING_DESC_F_WRITE ou 0)
 *
 */
int virtioFournirBuffer(VirtioPeripherique * vp,
                        uint16_t id,
                        void * bu, int lg,
                        uint16_t fl)
{
   return virtioFournirBuffers(vp, id, &bu, &lg, 1, fl);
}

/**
 * @brief Fournir plusieurs buffers au périphérique.
 *
 * @param vp   le périphérique virtio concerné
 * @param id   index de la file
 * @param bu   les buffers (tableau de pointeurs sur les données/la place)
 * @param lg   la taille des buffers
 * @param nb   le nombre de buffers
 * @param fl   lecture/écriture (VRING_DESC_F_WRITE ou 0)
 * @return     le nombre de buffers réellement fournis
 * 
 * L'idée est de fournir une chaîne de buffers . WARNING pas d'erreur gérée !
 */
int virtioFournirBuffers(VirtioPeripherique * vp,
                         uint16_t id,
			 void * bu[], int lg[], int nb,
			 uint16_t fl)
{
   int                       n;
   VirtioFileVirtuelle     * fv = &(vp->filesVirtuelles[id]);
   VirtioDescripteurBuffer * vb;
   int                       prochainDesc = fv->prochainDescripteur;
   uint32_t                  ad;
   
   nbFournis+=nb;

   for (n = 0 ; (n < nb) && (fv->nbDescripteursLibres); n++) {
      // On va chercher un descripteur de buffer (2.4.1.1 (a))
      // on sait qu'il en reste puisqu'on les compte
      vb = &(fv->tableDescripteurs[(prochainDesc + n)%fv->taille]);

      //      printk("[7]\n");
      //printk("[7](0x%x) %d %d/%d %d", vp, prochainDesc, n, nb, fv->nbDescripteursLibres);
      
      // L'adresse des données (2.4.1.1 (b))
      ad = (uint32_t)bu[n];
      vb->adresse = (uint64_t)ad;
      
      // La longueur des données (2.4.1.1 (c))
      vb->longueur = lg[n]; 
   
      // On l'initialise en lecture/écriture (2.4.1.1 (d))
      vb->flags = fl;

      // On chaîne (2.4.1.1 (e))
      if ((n < nb -1) && (fv->nbDescripteursLibres > 1)) {
         vb->flags |= VRING_DESC_F_NEXT;
         vb->suivant = (fv->prochainDescripteur + n + 1)%fv->taille;
      } else {
         vb->suivant = 0;
      }
      
      // On le met dans les disponibles (2.4.1.2)
      if (n == 0) {   // WARNING pour moi il y a doute ici !
         fv->buffersDisponibles->indicesDesBuffer
           [(fv->buffersDisponibles->indice+n)%fv->taille] =
            prochainDesc;
      }

      // Un de moins qui soit libre
      fv->nbDescripteursLibres--;
   }

   //   printk("[7]/%d/", n);
   if (n == 0) {
     // printk("[7]FINI");
      return n;
   }
   
   barriereMemoire();  // WARNING, c'est là ?

   // On incremente le nombre de dispo (2.4.1.3)
   fv->buffersDisponibles->indice = fv->buffersDisponibles->indice + 1;

   // On a utilisé n buffers
   fv->prochainDescripteur = (fv->prochainDescripteur + n) % fv->taille;
   
   barriereMemoire();
   
   // On prévient l'équipement
   outw((uint16_t)(vp->pciEquipement->adresseES + VIRTIO_HIST_FILE_NOTIF), id);
   nbAcceptes += n;
   
   //   printk("[7]DONE");
   return n;
}

/**
 * @brief on va récupérer des buffers
 * 
 * @return Le nombre de pointeurs initialisés
 *
 * Voir [3] section 2.4.2 "Receiving Used Buffers From The Device"
 *
 * On fait au plus simple : on renvoie un ensemble de buffers.
 * Attention, on renvoie des pointeurs vers les buffers virtio, pas de
 * nouveaux pointeurs alloués. L'appelant doit donc immédiatement en
 * recopier le contenu.
 */
int virtioFileRecupererBuffers(VirtioFileVirtuelle * fv,
			       void * bu[], int lg[], int nb)
{
   uint16_t indiceBuffer;
   uint32_t longueur;     // du buffer en cours de traitement
   int      result = 0;
   int      finDeChaine;
   uint32_t ad;

   // Ai-je vraiment des choses à récupérer ?
   if (fv->dernierIndiceUtilise == fv->buffersUtilises->indice) {
      return result;
   }

   barriereMemoire();  // WARNING, c'est là ?

   while ((fv->dernierIndiceUtilise != fv->buffersUtilises->indice) && (result < nb)) {
      // Récupération de l'indice du descripteur libéré
      indiceBuffer = fv->buffersUtilises->elementsUtilises
	                      [fv->dernierIndiceUtilise % fv->taille].indiceBuffer;
      longueur = fv->buffersUtilises->elementsUtilises
	                      [fv->dernierIndiceUtilise % fv->taille].longueur;
      do {
         // On récupère les données et leur longueur
         ad = (uint32_t)fv->tableDescripteurs[indiceBuffer].adresse;

         bu[result] = (void *) ad;
	 lg[result] = min(longueur, fv->tableDescripteurs[indiceBuffer].longueur); 
         longueur -= lg[result];
	 
	 result++;  // Ca en fait un de plus !

	 // Cela peut être le premier d'une chaîne
	 finDeChaine = !(fv->tableDescripteurs[indiceBuffer].flags & VRING_DESC_F_NEXT);
	 indiceBuffer = fv->tableDescripteurs[indiceBuffer].suivant;

	 // On continue tant qu'il y en a et qu'on a de la place pour
	 // les fournir
      } while ((result < nb)
	       && (!finDeChaine));

      // On vient de traiter un buffer (peut-être une chaîne)
      fv->dernierIndiceUtilise++;  
   }
   // On a donc récupéré result descripteurs
   fv->nbDescripteursLibres += result;   //WARNING pas forcément dans l'ordre !
   nbRendus += result;

   //   virtioAfficherFile(fv);
   //printk("[7] f %d, a %d, r %d\n", nbFournis, nbAcceptes, nbRendus);
   return result;
}

/**
 * @brief Interdiction des interruptions sur un périphérique virtio
 */
void virtioPeripheriqueInterdireInterruption(VirtioPeripherique * vp)
{
    for (int numFile = 0; numFile < MANUX_VIRTIO_NB_MAX_FILES; numFile++) {
       virtioFileInterdireInterruption(&(vp->filesVirtuelles[numFile]));
    }
}

void virtioPeripheriqueAutoriserInterruption(VirtioPeripherique * vp)
{
   for (int numFile = 0; numFile < MANUX_VIRTIO_NB_MAX_FILES; numFile++) {
      virtioFileAutoriserInterruption(&(vp->filesVirtuelles[numFile]));
   }
}

/**
 * @brief Interdiction des interruptions sur une file
 */
void virtioFileInterdireInterruption(VirtioFileVirtuelle * fv)
{
  fv->buffersDisponibles->flags = 1;
}

/**
 * @brief Autorisation des interruptions sur une file
 */
void virtioFileAutoriserInterruption(VirtioFileVirtuelle * fv)
{
  fv->buffersDisponibles->flags = 0;
}

void virtioEtatFile(VirtioFileVirtuelle *fv);
void virtioEtatFile(VirtioFileVirtuelle *fv) {
  printk_debug(DBG_KERNEL_VIRTIO, "u.i=%d a.i=%d\n",
               fv->buffersUtilises->indice,
	       fv->buffersDisponibles->indice);
}

/**
 * @brief La fonction suivante prend la main sur un buffer de la file
 *
 * Si la valeur de retour est non NULL, c'est un (pointeur sur un
 * descripteur de) buffer qui, à partir de maintenant, est
 * manipulable.
 * La valeur de retour pourra être non NULL s'il existe au moins un
 * buffer marqué comme disponible par le périphérique.
 * Sur une file en émission, ce sera un buffer vide que l'on
 * reprend au périphérique qui en a consommé le contenu
 * Sur une file en réception, ce sera un buffer plein que l'on va
 * traiter.
 *
 * Attention, dans cette description il faut prendre le sens de 
 * "buffer" pour "chaine de buffers".
 *
 * Cette fonction est invoquée dans la partie basse des pilotes, avec
 * les interruptions masquées pour cette file (et celles du
 * périphérique).
 */
VirtioDescripteurBuffer * virtioFilePrendreBuffer(VirtioFileVirtuelle *fv)
{
   uint16_t                  indiceBuffer;
   VirtioDescripteurBuffer * result = NULL;

   // Il y a un buffer si l'indice a changé
   if (fv->dernierIndiceUtilise != fv->buffersUtilises->indice) {
      // L'indice est donné par le périphérique dans les utilisés 
      indiceBuffer = fv->buffersUtilises->elementsUtilises
	                      [fv->dernierIndiceUtilise % fv->taille].indiceBuffer;

      // On récupère le descripteur correspondant
      result = fv->tableDescripteurs + indiceBuffer;

      // On peut avancer puisqu'on vient d'en utiliser un
      fv->dernierIndiceUtilise++;
   }

   return result;
}

/**
 * @brief Donner au périphérique la main sur un buffer.
 *
 * C'est la symétrique de la précédente ...
 */
void virtioFileDonnerBuffer(VirtioFileVirtuelle * fv, VirtioDescripteurBuffer * b)
{
   uint16_t indice;

   // Pour l'indice, on fait un peut d'arithmétique des pointeurs
   indice = b - fv->tableDescripteurs;
   printk_debug(DBG_KERNEL_VIRTIO, "On donne i=%d mis en %d\n", indice,
                fv->buffersDisponibles->indice);
   

   // On le place dans les disponibles pour le périphérique (2.4.1.2)
   fv->buffersDisponibles->indicesDesBuffer
     [(fv->buffersDisponibles->indice)%fv->taille] = indice;

   barriereMemoire();
   
   // On incremente le nombre de dispo (2.4.1.3)
   fv->buffersDisponibles->indice = fv->buffersDisponibles->indice + 1;   
}

/**
 * @brief Prévenir le périphérique que des buffers sont disponibles 
 *
 * WARNING : ne pas le faire si le périphérique ne le souhaite pas
 * (voir 2.4.1.4)
 */
void virtioFilePrevenir(VirtioFileVirtuelle * fv)
{
   PCIEquipement * pciEquipement = fv->peripherique->pciEquipement;
   uint16_t        id = fv->numero;

   uint16_t n;
   printk_debug(DBG_KERNEL_VIRTIO, "On previent la file %d (avail.idx = %d)\n",
                id, fv->buffersDisponibles->indice);
   printk_debug(DBG_KERNEL_VIRTIO, "Premiers elements %d %d\n",
                fv->buffersDisponibles->indicesDesBuffer[0],
                fv->buffersDisponibles->indicesDesBuffer[1]);
   n = fv->buffersDisponibles->indicesDesBuffer[0];
   printk_debug(DBG_KERNEL_VIRTIO, "Buf1 (%d): (lg %d), f %d, n=%d\n", n,
                fv->tableDescripteurs[n].longueur,
                fv->tableDescripteurs[n].flags,
                fv->tableDescripteurs[n].suivant);
   if (fv->tableDescripteurs[n].suivant != 0 ) {
      n = fv->tableDescripteurs[n].suivant;
      printk_debug(DBG_KERNEL_VIRTIO, "     (%d): (lg %d), f %d, n=%d\n", n,
		   fv->tableDescripteurs[n].longueur,
		   fv->tableDescripteurs[n].flags,
		   fv->tableDescripteurs[n].suivant);
   };

   outw((uint16_t)(pciEquipement->adresseES + VIRTIO_HIST_FILE_NOTIF), id);
}

/**
 * @brief Sortir un buffer de sa file virtuelle
 *
 * Le but de cette fonction est de garder trace d'un buffer qui a été
 * rendu par le périphérique, mais qu'on ne replace pas sur la liste
 * des disponibles (par exemple parce que l'on n'a pas immédiatement
 * de données à lui fournir).
 */  
void virtioFileLibererBuffer(VirtioFileVirtuelle *fv,
                             VirtioDescripteurBuffer *b)
{
   uint16_t idx;

   assert(fv->nbBuffersLibres < fv->taille);

   // Un peu d'arithmétique sur les pointeurs
   idx = b - fv->tableDescripteurs;

   // Un libre de plus
   fv->buffersLibres[fv->prochainBufferLibre] = idx;
   fv->prochainBufferLibre = (fv->prochainBufferLibre + 1) % fv->taille;
   fv->nbBuffersLibres++;

   printk_debug(DBG_KERNEL_VIRTIO, "NbL=%d Nxt=%d (%d)\n", fv->nbBuffersLibres, fv->prochainBufferLibre, fv->taille);
}

/**
 * @brief Obtention d'un buffer "libre"
 *
 * Cette fonction renvoit un (descripteur de) buffer libre, au sens de
 * la fonction  virtioFileLibererBuffer, ou NULL s'il n'y en a pas.
 */
VirtioDescripteurBuffer * virtioFileBufferLibre(VirtioFileVirtuelle *fv)
{
   VirtioDescripteurBuffer * result = NULL;
   uint16_t n = (fv->prochainBufferLibre + fv->taille - fv->nbBuffersLibres ) % fv->taille;
     
   if (fv->nbBuffersLibres > 0) {
      fv->nbBuffersLibres--;
      result = fv->tableDescripteurs + fv->buffersLibres[n];
   }

   return result ;  
}

/**
 * @brief Partie basse générique d'un périphérique virtio 
 *
 * Cette fonction "générique" implante la partie basse pour un
 * périphérique qui utilise deux files, l'une en entrée, l'autre en
 * sortie (du point de vue du pilote). On peut supprimer l'une ou
 * l'autre si nécessaire.
 */
void virtioPartieBasseGenerique(VirtioFileVirtuelle * fve, VirtioFileVirtuelle * fvs)
{
   VirtioDescripteurBuffer *vdb;
   booleen buffersDonnes = FALSE;

   do {
      // Les interruptions doivent déjà avoir été interdites dans la
      // partie haute, mais en fait, ce n'est même pas nécessaire, car
      // plusieurs interruptions peuvent avoir programmé l'exécution
      // de cette partie basse, on va tout traiter. Il est donc
      // nécessaire de s"assurer qu'elles sont interdites
      virtioFileInterdireInterruption(fve);
      virtioFileInterdireInterruption(fvs);

      // Pour une file en entrée (du point de vue du pilote)
      // On récupère tous les buffers entrants dispo, on les traite
      // puis on les redonne au périphérique
      while ((vdb = virtioFilePrendreBuffer(fve)) != NULL) {
         fve->traiterBuffer(fve, vdb);
         virtioFileDonnerBuffer(fve, vdb);
         buffersDonnes = TRUE;
      } 

      // Pour une file en sortie (du point de vue du pilote)
      // On récupère tous les buffers traités par le périphérique et
      // on les marques comme libres pour un prochain usage.
      while ((vdb = virtioFilePrendreBuffer(fvs)) != NULL) {
         virtioFileLibererBuffer(fvs, vdb);
      } 
      
      // On peut désormais autoriser les interruptions
      virtioFileAutoriserInterruption(fve);
      virtioFileAutoriserInterruption(fvs);

      // On doit maintenant s'assurer qu'une interruption n'a pas été
      // "perdue" juste avant leur autorisation. On se retrouverai
      // alors avec un buffer non traité et peut-être plus
      // d'occasion de le traiter (si la file est pleine, ou s'il n'y
      // a plus d'interruption) la barrière mémoire nous permet de
      // s'assurer que la lecture que l'on va faire dans la condition
      // de sortie de la boucle ne se fait pas tromper par un cache.
      barriereMemoire();

   } while ((virtioFileBufferUtilise(fve)) || (virtioFileBufferUtilise(fvs)));

   // Si on a traité et rendu des buffers en entrée, on notifie la
   // file   
   if (buffersDonnes) {
      virtioFilePrevenir(fve);
   }
}

/**
 * @brief Une file a-t-elle au moins un buffer utilisé ?
 *
 * Attention, ici utilisé s'entend au sens du périphérique, un tel
 * buffer est alors utilisable par le pilote
 */
booleen virtioFileBufferUtilise(VirtioFileVirtuelle * fv)
{
   return (fv->dernierIndiceUtilise != fv->buffersUtilises->indice);
}

/**
 * @brief Le suivant dans une chaîne de buffers
 */
VirtioDescripteurBuffer *virtioBufferSuivant(VirtioFileVirtuelle *fv, VirtioDescripteurBuffer *b) {
   return fv->tableDescripteurs + b->suivant;
}

/**
 * @brief Quel est l'indice d'un buffer dans une file ?
 */
uint16_t virtioFileBufferIndice(VirtioFileVirtuelle *fv,
                                VirtioDescripteurBuffer *b)
{
   return b - fv->tableDescripteurs;
}
