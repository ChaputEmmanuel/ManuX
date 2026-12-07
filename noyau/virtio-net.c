/**
 * @file virtio-net.c
 * 
 *                                                             (C) Manu Chaput 2020-2026
 */
#include <manux/atomique.h>
#include <manux/string.h>      // memcpy
#include <manux/kmalloc-zs.h>
#include <manux/virtio.h>
#include <manux/interface-reseau.h>
#include <manux/ethernet.h>
#include <manux/kmalloc.h>
#include <manux/virtio-net.h>
#include <manux/memoire.h>      // allouerPages
#include <manux/pci.h>          // Pour aller récupérer l'irq, on doit
				// pouvoir s'en passer avec une
				// fonction dans virtio
#include <manux/io.h>           // outb
#include <manux/debug.h>
#include <manux/errno.h>

#ifdef MANUX_RESEAU            // Est-ce que ça a vraiment du sens ?
#   include <manux/reseau.h>
#endif
#ifdef MANUX_BUFFER_RESEAU     // Idem ? (un peu plus, à la limite)
#   include <manux/buffer-reseau.h>
#endif

// La taille des buffers utilisés par virtio réseau
#ifndef VIRTIO_TAILLE_TRAME_MAX
#   define VIRTIO_TAILLE_TRAME_MAX   2000
#endif

#define VR_FILE_RECEPTION 0
#define VR_FILE_EMISSION  1

/**
 * Les caractéristiques spécifiques au réseau
 */
#define VIRTIO_NET_F_CSUM                   0x00000001   //  0
#define VIRTIO_NET_F_GUEST_CSUM             0x00000002   //  1
#define VIRTIO_NET_F_CTRL_GUEST_OFFLOADS    0x00000004   //  2
#define VIRTIO_NET_F_MAC                    0x00000020   //  5
#define VIRTIO_NET_F_GUEST_TSO4             0x00000080   //  7
#define VIRTIO_NET_F_GUEST_TSO6             0x00000100   //  8
#define VIRTIO_NET_F_GUEST_ECN              0x00000200   //  9
#define VIRTIO_NET_F_GUEST_UFO              0x00000400   // 10
#define VIRTIO_NET_F_HOST_TSO4              0x00000800   // 11
#define VIRTIO_NET_F_HOST_TSO6              0x00001000   // 12
#define VIRTIO_NET_F_HOST_ECN               0x00002000   // 13
#define VIRTIO_NET_F_HOST_UFO               0x00004000   // 14
// Le pilote sait fusionner les buffers
#define VIRTIO_NET_F_MRG_RXBUF              0x00008000   // 15
#define VIRTIO_NET_F_STATUS                 0x00010000   // 16
#define VIRTIO_NET_F_CTRL_VQ                0x00020000   // 17
#define VIRTIO_NET_F_CTRL_RX                0x00040000   // 18
#define VIRTIO_NET_F_CTRL_VLAN              0x00080000   // 19 
#define VIRTIO_NET_F_GUEST_ANNOUNCE         0x00200000

/**
 * @brief Description d'un périphérique virtio réseau
 *
 * C'est à la fois une interface réseau et un périphérique virtio
 */
typedef struct VirtioReseau_t {
   VirtioPeripherique  * virtioPeripherique;
   ReseauInterface     * reseauInterface; //< L'interface réseau associée
   uint16_t              nbItRecues; // A voir si ça ne peut pas aller dans virtio
} VirtioReseau;

/**
 * @brief Description de l'entête ajouté par virtio net
 */
typedef struct __attribute__((__packed__)) _VirtioReseauEntete {
   uint8_t   flags; 
   uint8_t   typeGSO;
   uint16_t  longueurEntete;
   uint16_t  tailleGSO;
   uint16_t  debutSommeControle;
   uint16_t  decalageSommeControle;
  //uint16_t  nombreBuffers;  (si on gère VIRTIO_NET_F_MRG_RXBUF)
} VirtioReseauEntete;

/**
 * WARNING : pour le moment on crée un unique périphérique
 */
VirtioReseau _virtioReseau;
VirtioReseau * leSeulVirtioReseau = &_virtioReseau;


/**
 * WARNING : Une affreuse trame ARP requete
 */
uint8_t requeteARP[] = {
      0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xc0, 0xff,
      0xee, 0xde, 0xad, 0xbe, 0x08, 0x06, 0x00, 0x01,
      0x08, 0x00, 0x06, 0x04, 0x00, 0x01, 0xc0, 0xff,
      0xee, 0xde, 0xad, 0xbe, 0x0a, 0x00, 0x02, 0x0f,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0a, 0x00,
      0x02, 0x02
   };
uint8_t requeteARP2[] = {
      0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xc0, 0xff,
      0xee, 0xde, 0xad, 0xbe, 0x08, 0x06, 0x00, 0x01,
      0x08, 0x00, 0x06, 0x04, 0x00, 0x01, 0xc0, 0xff,
      0xee, 0xde, 0xad, 0xbe, 0x0a, 0x00, 0x02, 0x0f,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0a, 0x00,
      0x02, 0x02
   };

/**
 * WARNING une horreur
 */
uint8_t unBufferALaCon[4096] ={0};


/**
 * @brief Affichage d'un paquet
 */
[[maybe_unused]]
static
void netDumpPacket(uint8_t * packet, int lg)
{
   int i;
   for (i = 0; i < lg; i++) {
      printk("%2x ", packet[i]);
      if (i % 8 == 7) printk(" ");
      if (i % 16 == 15) printk("\n");
   }
   if (i % 16 != 15) printk("\n");
}

/**
 * @brief Partie basse de la réception d'une trame
 *
 * Lorsque le périphérique nous prévient, on doit aller chercher une
 * trame (ou plusieurs) sur la file de réception.
 */
static
void virtioNetRecevoirTrame(ReseauInterface * ir)
{
   VirtioReseau        * vr = (VirtioReseau *)ir->prive;
   VirtioFileVirtuelle * fv = &(vr->virtioPeripherique->filesVirtuelles[VR_FILE_RECEPTION]);
   VirtioFileVirtuelle * fve = &(vr->virtioPeripherique->filesVirtuelles[VR_FILE_EMISSION]);

   atomiqueTestInit(&ir->receptionEnAttente, FALSE, TRUE);
   virtioPartieBasseGenerique(fv, fve);
   
}

/**
 * @brief La fonction de traitement d'un buffer pour la file de réception
 *
 * C'est cette fonction qui sera invoqué par la partie basse générique
 * lors de la mise à disposition d'un buffer sur la file de réception.
 */
void virtioNetTraiterBufferRecu(VirtioFileVirtuelle * fvr,
                                VirtioDescripteurBuffer * vdb);
void virtioNetTraiterBufferRecu(VirtioFileVirtuelle * fvr,
                                VirtioDescripteurBuffer * vdb)
{
   VirtioReseau * vr = (VirtioReseau *)fvr->peripherique->prive;
   VirtioDescripteurBuffer *vdbTrame = virtioBufferSuivant(fvr, vdb);
   
#ifdef MANUX_BUFFER_RESEAU
   if (vdbTrame->longueur > 0) {
      BufferReseau * br;
  
      // On fait une copie, mais ce serait mieux d'avoir fourni un buffer
      br = bufferReseauInitialiser((BufferReseau *)(uint32_t)vdbTrame->adresse, vdbTrame->longueur);
      br->interfaceReception = vr->reseauInterface;

      // On la traite comme une trame Ethernet
      ethernetRecevoirTrame(br);
      
      // On va maintenant le placer dans une liste qui sera traitée plus tard.
      listeBufferReseauInserer(listeBuffersRecus, br);
   }
#endif
   
   printk_debug(DBG_KERNEL_NET, "%d IT recues, trame : lg %d\n",
		vr->nbItRecues, vdbTrame->longueur);

   vr->reseauInterface->nbReceptions ++;
   
}


/**
 * @brief
static
void virtioNetRecevoirTramePartieBasse(void * _vr)
{
   VirtioReseau * vr = (VirtioReseau *)_vr;
  
   printk("C'est triste je ne fais rien avec %d!\n", vr);
}
 */

/**
 * @brief

void virtioReseauPoll(void)
{
  virtioNetRecevoirTrame(&leSeulVirtioReseau);
}
 */
/**
 * @brief Handler de l'interruption
 *
 *  Cf [3] section 2.4.2
 */
static
void virtioNetGestionInt(void * pr)
{
   VirtioReseau * vr = (VirtioReseau *) pr;
   uint8_t isr;

   vr->nbItRecues++;
   
   printk_debug(DBG_KERNEL_NET, "Interruption %d !!!\n", vr->nbItRecues);

   // On va lire (et mettre à zéro) le champ status de l'isr
   inb((uint16_t)(vr->virtioPeripherique->pciEquipement->adresseES +
                  VIRTIO_HIST_ISR),
       isr);

   // Si le bit était à 1, c'est que c'est bien pour nous, on va donc
   // traiter cette interruption. Sinon, on arrête de suite pour
   // laisser la main au périphérique concerné
   if (isr & 0x1) {
      printk_debug(DBG_KERNEL_NET, "C'est pour moi, ...\n");

      // On ne veut plus être embêté
      virtioPeripheriqueInterdireInterruption(vr->virtioPeripherique);

      // On note qu'il va falloir invoquer la partie basse
      vr->reseauInterface->receptionEnAttente = TRUE;
   } else {
       printk_debug(DBG_KERNEL_NET, "Cette IT n'est pas pour moi, ...\n");
   }
}


/**
 * @brief Description du pilote virtio
 */
ReseauPilote virtioPiloteReseau = {
   .nom = "virtio-net",
   //   .emettre = virtioNetEmettre
};

/**
 * @brief Création des buffers de la file de réception
 */
static void virtioNetAllouerBuffersReception(VirtioFileVirtuelle * fr)
{
   void *pointeur;
   VirtioDescripteurBuffer *b1, *b2;

   // ATTENTION ici je tente de passer des trames de taille max uniquement
   // d'où VIRTIO_TAILLE_TRAME_MAX qui remplace sizeof ...
   
   // Pas de malloc, ... WARNING : pourquoi /2 !?
   pointeur = allouerPages(NB_PAGES(fr->taille*(sizeof(VirtioReseauEntete)
						+ VIRTIO_TAILLE_TRAME_MAX)/2));
   assert(pointeur != NULL); // WARNING à traiter

   // Pour la file de réception, on va prendre un par un les buffers
   // (ils sont tous définis comme libres à la création de la file),
   // les initialiser, puis les fournir au périphérique.
   // On va construire des chaines de 2 buffers, d'où le taille/2
   for (int n = 0; n < fr->taille/2; n++) {
      // On récupère les descripteurs libres
      b1 = virtioFileBufferLibre(fr);
      assert(b1 != NULL);

      b2 = virtioFileBufferLibre(fr);
      assert(b2 != NULL);

      // On construit le premier avec un entête
      b1->adresse = (uint64_t)(uint32_t)pointeur;
      b1->longueur = sizeof(VirtioReseauEntete);
      b1->suivant = virtioFileBufferIndice(fr, b2);
      b1->flags = VRING_DESC_F_WRITE | VRING_DESC_F_NEXT; // Une chaine

      pointeur += sizeof(VirtioReseauEntete);

      // On construit le second pour la trame
      b2->adresse = (uint64_t)(uint32_t)pointeur;
      b2->longueur = VIRTIO_TAILLE_TRAME_MAX;
      b2->flags = VRING_DESC_F_WRITE;
      b2->suivant = NULL;
      if (n == 0) {
        printk_debug(DBG_KERNEL_NET,
                     "Pr2 lg=%d (%d), fl=%d (%d), nx=%d\n",
                     b2->longueur, VIRTIO_TAILLE_TRAME_MAX, b2->flags, VRING_DESC_F_WRITE, b2->suivant); 
      }

      pointeur += VIRTIO_TAILLE_TRAME_MAX;

      // On fournit la chaîne au périphérique
      virtioFileDonnerBuffer(fr, b1);
   }
   barriereMemoire();
   virtioFilePrevenir(fr);
}

/**
 * @brief Création des buffers de la file d'émission
 */
static void virtioNetAllouerBuffersEmission(VirtioFileVirtuelle *fe)
{
   void *pointeur;
   VirtioDescripteurBuffer *b1, *b2;
   VirtioDescripteurBuffer ** tableDescripteurs;
 
   // Pour la file d'émission, on va juste initialiser les
   // buffers. Ils sont considérés comme libres et  ils vont le rester
   // pour le moment.
   fe = &(leSeulVirtioReseau->virtioPeripherique->filesVirtuelles[VR_FILE_EMISSION]);
   pointeur = allouerPages(NB_PAGES(fe->taille*(sizeof(VirtioReseauEntete)
						+ VIRTIO_TAILLE_TRAME_MAX)/2));
   assert(pointeur != NULL); // WARNING à traiter

   // On doit conserver les descripteurs le temps de l'init
   tableDescripteurs = (VirtioDescripteurBuffer**)kmalloc(fe->taille*sizeof(VirtioDescripteurBuffer*)/2);
		       
   for (int n = 0; n < fe->taille/2; n++) {

      // On récupère les descripteurs libres
      b1 = virtioFileBufferLibre(fe);
      assert(b1 != NULL);

      b2 = virtioFileBufferLibre(fe);
      assert(b2 != NULL);

      // On construit le premier avec un entête
      b1->adresse = (uint64_t)(unsigned long)pointeur;
      b1->longueur = sizeof(VirtioReseauEntete);
      b1->suivant = virtioFileBufferIndice(fe, b2);
      b1->flags = 0;

      pointeur += sizeof(VirtioReseauEntete);

      // On construit le second pour la trame
      b2->adresse = (uint64_t)(unsigned long)pointeur;
      b2->longueur = VIRTIO_TAILLE_TRAME_MAX;
      b2->flags = 0;
      b2->suivant = NULL;

      pointeur += VIRTIO_TAILLE_TRAME_MAX;

      // La chaîne est libre pour le moment
      tableDescripteurs[n] = b1;
   }
   
   // On remet les buffers dans la liste des libres
   for (int n = 0; n < fe->taille/2; n++) {
      virtioFileLibererBuffer(fe, tableDescripteurs[n]);
   }
   kfree(tableDescripteurs);  
}

/**
 * @brief Initialisation d'un périphérique réseau virtio
 *
 * Séquence d'après [3] page 25 et section 2.2.1 (voir aussi [1]
 * section 3 mais en restant prudent !)
 *
 *   WARNING : pour le moment je n'en initialise qu'un !!!
 *
 */
static
int virtioNetInitPeripherique(int PCINumeroPeripherique)
{
   PCIEquipement       * pciEquip;  
   uint8_t               addr;
   
   // L'interface que l'on initialise
   ReseauInterface * reseauInterface;
   uint8_t           adresseMAC[6];

   // Les files d'émission et réception
   VirtioFileVirtuelle *fe, *fr;
   
   // Essayons d'allouer l'interface
   reseauInterface = (ReseauInterface *)kmalloc(sizeof(ReseauInterface));
   if (reseauInterface == NULL) {
      return -ENOMEM;
   }
   printk_debug(DBG_KERNEL_NET, "Interface allouee !\n");

   // Pour retrouver les propriétés virtio
   leSeulVirtioReseau->virtioPeripherique = (VirtioPeripherique *) kmalloc(sizeof(VirtioPeripherique));
   if (leSeulVirtioReseau->virtioPeripherique == NULL) {
      return -ENOMEM;
   }
   
   // On renseigne la structure
   virtioInitPeripheriquePCI(
       leSeulVirtioReseau->virtioPeripherique, PCINumeroPeripherique,
       VIRTIO_NET_F_GUEST_CSUM       // C'est pas moi qui check
           | VIRTIO_NET_F_GUEST_TSO4 // Je ne fais pas de TSO
           | VIRTIO_NET_F_GUEST_TSO6 | VIRTIO_NET_F_GUEST_UFO // Pas d'UFO svp
           | VIRTIO_NET_F_MRG_RXBUF // Je ne merge pas les buffers
           | VIRTIO_NET_F_CTRL_VQ,  // Pas de canal de contrôle
       leSeulVirtioReseau,
       virtioNetGestionInt);

   printk_debug(DBG_KERNEL_NET, "Peripherique PCI initialise !\n");

   // On va tout de suite remplir les files de buffers. C'est
   // nécessaire en réception, autant le faire aussi pour l'émission
   // ([3] page 26 point 5)
   fr = &(leSeulVirtioReseau->virtioPeripherique->filesVirtuelles[VR_FILE_RECEPTION]);
   fe = &(leSeulVirtioReseau->virtioPeripherique->filesVirtuelles[VR_FILE_EMISSION]);
   virtioNetAllouerBuffersReception(fr);
   virtioNetAllouerBuffersEmission(fe);
   printk_debug(DBG_KERNEL_NET, "Buffers alloues !\n");
   
   // On va utiliser en guise de partie basse la fonction générique de
   // virtio : virtioPartieBasseGenerique. Elle a besoin d'une
   // fonction de traitement qui sera apppliquée à chaque buffer
   // utilisé avant de le redonner au périphérique ou de le déclarer libre.
   // La fonction de traitement d'un buffer émis est NULL, car on n'a
   // rien à faire sur un buffer que nous rend le périphérique.
   fe->traiterBuffer = NULL;

   // La fonction de traitement d'un buffer reçu est en revanche
   // importante, puisque c'est finalement elle qui reçoit la trame.
   fr->traiterBuffer = virtioNetTraiterBufferRecu;

   // Lecture de l'adresse IEEE
   pciEquip = leSeulVirtioReseau->virtioPeripherique->pciEquipement;
   for (int i = 0; i < 6; i++){
      inb((uint16_t)(pciEquip->adresseES + 0x14 + i), addr);
      adresseMAC[i] = addr;
   }
   printk_debug(DBG_KERNEL_NET, "MAC lue !\n");   

   // On initialise l'interface réseau, qui est de type Ethernet ... 
   ethernetInitialiserInterface(reseauInterface, adresseMAC);

   // ... mais avec des spécificités liées à virtio
   reseauInterface->pilote = &virtioPiloteReseau;
   reseauInterface->prive = leSeulVirtioReseau;
   leSeulVirtioReseau->reseauInterface = reseauInterface;
   reseauInterface->recevoirTrame = virtioNetRecevoirTrame;

   // On l'enregistre auprès du système réseau
   reseauAjouterInterface(reseauInterface);

   // On peut maintenant autoriser les réceptions
   virtioPeripheriqueAutoriserInterruption(
       leSeulVirtioReseau->virtioPeripherique);
   
   printk_debug(DBG_KERNEL_NET, "Peripherique reseau initialise\n");

   return ESUCCES;
}

/**
 * @brief Émission d'une trame via une interface ...
 */
void virtioNetEmettre(VirtioReseau * vr, BufferReseau * b, uint8_t * adresse)
{
   VirtioDescripteurBuffer *be; // Pour l'entête virtio
   VirtioDescripteurBuffer *bt; // Pourla trame elle même
   VirtioReseauEntete *virtioReseauEntete;
   VirtioFileVirtuelle   * f = &(vr->virtioPeripherique->filesVirtuelles[VR_FILE_EMISSION]);

   printk_debug(DBG_KERNEL_NET, "IN\n");

   // On construit l'entête liaison, en se fondant sur ethernet
   ethernetInitialiserEntete(vr->reseauInterface, b, adresse);

   // La file d'émission
   f = &(vr->virtioPeripherique->filesVirtuelles[1]);
   
   // On va chercher un buffer disponible
   be = virtioFileBufferLibre(f);

   // C'est l'Entête virtio (taille et flags déjà initialisés)
   virtioReseauEntete = (VirtioReseauEntete *)(uint32_t)be->adresse;
   
   // On a peuplé la file avec des chaînes de 2 buffers
   bt = virtioBufferSuivant(f, be);
   assert(bt != NULL);
   
   // On construit l'en-tête dans le premier
   // On ne délègue rien à l'interface
   virtioReseauEntete->flags = 0;
   virtioReseauEntete->typeGSO = 0;
   virtioReseauEntete->longueurEntete = 0;
   virtioReseauEntete->debutSommeControle = 0;
   virtioReseauEntete->decalageSommeControle = 0;

   // On copie les données dans le second
   memcpy((void*)(uint32_t)bt->adresse, b->donnees, b->taille);
   bt->longueur = b->taille;

   // On fournit la chaîne et on notifie
   virtioFileDonnerBuffer(f, be);
   virtioFilePrevenir(f);

   printk_debug(DBG_KERNEL_NET, "OUT\n");
} 

/**
 * @brief Initialisation des périphériques
 *
 * Cette fonction est sensée chercher toutes les interfaces réseaux
 * virtio et les configurer. Pour le moment elle n'en gère qu'une !
 */
int virtioNetInit(void)
{
   int PCINumeroPeripherique;
  
   printk_debug(DBG_KERNEL_NET, "IN\n");

   // On s'identifie comme pilote réseau
   reseauEnregistrerPilote(&virtioPiloteReseau);

   // On va chercher un peripherique virtio net
   printk_debug(DBG_KERNEL_NET, "Je cherche un PCI vendeur/Id %d/%d\n",
		PCI_VENDEUR_VIRTIO,PCI_PERIPHERIQUE_VIRTIO_NET);
   PCINumeroPeripherique = PCIObtenirProchainEquipement(PCI_VENDEUR_VIRTIO,
							PCI_PERIPHERIQUE_VIRTIO_NET, -1);

   // Si on n'en trouve pas
   if (PCINumeroPeripherique < 0) {
      printk_debug(DBG_KERNEL_NET, "Pas de peripherique reseau virtio\n");
      return ENOENT;
   }

   // Si on a un périphérique, the show must go on !
   printk_debug(DBG_KERNEL_NET, "Peripherique PCI %d\n", PCINumeroPeripherique);

   // Initialisation de l'unique périphérique pour le moment
   if (virtioNetInitPeripherique(PCINumeroPeripherique) == 0) {
      printk_debug(DBG_KERNEL_NET, "Peripherique initialise !\n");
   }

   // Test d'émission
   //virtioNetEmettre(&virtioReseau, requeteARP);

   printk_debug(DBG_KERNEL_NET, "out\n");
   return ESUCCES;
}

//Pour voir si je peux en faire 2 et avoir 2 IT
void virtioNetTestDeuxiemeEmission(void)
{
   printk_debug(DBG_KERNEL_NET, "in\n");
   //   virtioNetEmettre(&virtioReseau, requeteARP2);
   printk_debug(DBG_KERNEL_NET, "out\n");
}
