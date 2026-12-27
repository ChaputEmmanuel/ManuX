/**
 * @file virtio.h
 *
 * WARNING : a faire rapidement
 *    . Passer le nombre de fv en paramètre de la création, de sorte
 *    notamment à savoir sur lesquelles autoriser/interdire les it, et
 *    pour ne pas en initialiser inutilement !
 *    . Attention pour autoriser/interdire les IT qui doit être
 *    globale sans MSI-X masi par file avec ...
 * 
 * WARNING : les fonctions fournirBuffers et recupererBuffers sont à
 * revoir. A priori en l'état, elles devraient fonctionner vu l'usage
 * que j'en fais. Mais je ne cherche pas à savoir quels descripteurs
 * de buffers sont libres, juste combien sont libres, et je les
 * utilise en round robin. On peut espérer qu'ils soient consommés et
 * rendu dans l'ordre dans lequel ils sont fournis, donc ça
 * passe. Mais il serait plus prudent de mettre en place une liste des
 * descripteurs libres (en plus c'est super simple).
 *
 * WARNING : je voudrais mettre toutes les définitions de types dans
 * le .c, mais le soucis c'est qu'elles doivent ensuite être utilisées
 * via des pointeurs (cf le premier champs de virtioReseauPeriph) et
 * comme pour le moment je n'ai pas de malloc, ...
 *
 *                                                       (C) E. Chaput 2022-2026
 */

#ifndef VIRTIO_DEF
#define VIRTIO_DEF

#include <manux/pci.h>          // virtio est un système PCI
#include <manux/types.h>

/**
 * Toujours pour éviter de jouer avec des structures dynamiques, nous
 * allons limiter le nombre de files virtuelles de chaque équipement
 * de type virtio.
 * Tant qu'on ne fait que des périphériques réseau, on n'a besoin que
 * de deux files, ...
 */
#ifndef MANUX_VIRTIO_NB_MAX_FILES
#   define MANUX_VIRTIO_NB_MAX_FILES 3
#endif

/**
 * Les identifiants de vendeur et équipements
 */
#define PCI_VENDEUR_VIRTIO               0x1AF4
#define PCI_PERIPHERIQUE_VIRTIO_NET      0x1000
#define PCI_PERIPHERIQUE_VIRTIO_CONSOLE  0x1003

/**
 * Les bits d'état du pilote
 */
#define VIRTIO_RESET       0x00
#define VIRTIO_ACKNOWLEDGE 0x01
#define VIRTIO_DRIVER      0x02
#define VIRTIO_DRIVER_OK   0x04
#define VIRTIO_FEATURES_OK 0x08

/**
 * Les caractéristiques générales
 */
#define VIRTIO_F_RING_INDIRECT_DESC         0x10000000   // 28 
#define VIRTIO_F_RING_EVENT_IDX             0x20000000   // 29

/**
 * La position des champs principaux de configuration d'une interface
 * conforme à la spécification 0.9.5 [3] (dite "legacy" dans [1] mais
 * avec une organisation différente!)
 */
#define VIRTIO_HIST_CAPA_EQUIP     0x00  // Les capacités de l'équipement
#define VIRTIO_HIST_CAPA_PILOTE    0x04  // Les capacités du pilote
#define VIRTIO_HIST_ADDRESS_FILE   0x08  // Numéro de page de la file
					 // sélectionnée
#define VIRTIO_HIST_TAILLE_FILE    0x0C  // Taille de la file
#define VIRTIO_HIST_FILE_SEL       0x0E  // Sélection de la file 
#define VIRTIO_HIST_FILE_NOTIF     0x10  // Notification de la file
#define VIRTIO_HIST_ETAT           0x12  // Etat du périph et du pilote
#define VIRTIO_HIST_ISR            0x13

/**
 * Les flags de paramètrage des files
 */
#define VRING_DESC_F_NEXT  1
#define VRING_DESC_F_WRITE 2

/**
 * Description d'un buffer (voir par exemple struct vring_desc dans [1]
 * Section 2.4.4 ou dans [3] annexe A)
 * 
 */
typedef struct __attribute__((__packed__)) _VirtioDescripteurBuffer {
   uint64_t adresse;
   uint32_t longueur;
   uint16_t flags;
   uint16_t suivant;
} VirtioDescripteurBuffer;

/**
 * Description d'un buffer "disponible" ([3] Section 2.3.4)
 */
typedef struct __attribute__((__packed__)) _VirtioBufferDisponible {
   uint16_t flags;
   uint16_t indice;
   uint16_t indicesDesBuffer[];
   //uint16_t evenementUtilise; // On ne peut pas le déclarer !
} VirtioBufferDisponible;

/**
 * Description des éléments utilisés
 */
typedef struct __attribute__((__packed__)) _VirtioElementUtilise {
   uint32_t indiceBuffer; // Dans la table des descripteurs
   uint32_t longueur;     // Le nombre d'octets utilisés
} VirtioElementUtilise;

/**
 * Description d'un buffer "utilisé"
 */
typedef struct __attribute__((__packed__)) _VirtioBufferUtilise {
   uint16_t              flags;
   uint16_t              indice;
   VirtioElementUtilise  elementsUtilises[];
   //uint16_t            evenementDisponible; // On ne peut pas le déclarer
} VirtioBufferUtilise;

/**
 * Description d'une file virtuelle. Le format de cette structure
 * n'est pas imposé par virtio, car elle est utilisée uniquement dans
 * ce pilote.
 */
typedef struct _VirtioFileVirtuelle VirtioFileVirtuelle;
typedef struct _VirtioPeripherique VirtioPeripherique;

typedef struct __attribute__((__packed__)) _VirtioFileVirtuelle {
   uint16_t taille;
  //WARNING les deux champs suivants devraient virer, je pense
   uint16_t                  prochainDescripteur; // Le prochain à utiliser
   uint16_t                  nbDescripteursLibres;// A-t-on encore des desc ?

   VirtioDescripteurBuffer * tableDescripteurs;   // La table des
 					          // descripteurs de
                                                  // buffer
   VirtioBufferDisponible  * buffersDisponibles ;
   VirtioBufferUtilise     * buffersUtilises;
   uint16_t                  dernierIndiceUtilise; // Au sens de buffersUtilises->indice

   // Lorsqu'un buffer est reçu par le pilote, c'est la fonction
   // traiterBuffer qui sera invoquée (si non NULL)
   void                   (* traiterBuffer)(VirtioFileVirtuelle *fvr,
                                VirtioDescripteurBuffer *vdb);

   // Sur une file, il faut égalament gérer les buffers libres,
   // c'est-à-dire ceux que le périphérique nous a rendus (donc ils ne
   // sont plus dans buffersUtilises) mais que l'on ne lui a pas
   // encore redonnés (donc ils ne sont pas encore dans
   // buffersDisponibles).
   unsigned int              nbBuffersLibres;
   uint16_t                  prochainBufferLibre;
   uint16_t                * buffersLibres;

   // Les deux informations suivantes permettent de savoir quelle
   // file de quel périphérique
   VirtioPeripherique      * peripherique;
   uint16_t                  numero;
} VirtioFileVirtuelle;

/**
 * @brief Description d'un périphérique virtio
 */
typedef struct __attribute__((__packed__)) _VirtioPeripherique {
   PCIEquipement       * pciEquipement;  // Pointeur sur les caractéristiques PCI
   uint32_t              caracteristiques;
   VirtioFileVirtuelle   filesVirtuelles[MANUX_VIRTIO_NB_MAX_FILES];
   void                * prive;  // Par exemple le pilote de haut niveau
} VirtioPeripherique;

/**
 * Initialisation d'un périphérique de type virtio accédé en PCI.
 * L'essentiel de ce qui suit est conforme à la v0.9.5 a priori,
 * pas à la v1.0
 *
 * @param vp      pointeur sur une structure déjà allouée (ou statique)
 * @param PCINum  l'identifiant PCI
 * @param masque  les caractéristiques à *ne pas* utiliser
 * @param prive   pointeur vers uns structure spécifique
 */
int virtioInitPeripheriquePCI(VirtioPeripherique *vp, int PCINum,
                              uint32_t masque, void *prive,
			      void (*handler)(void *));

/**
 * @brief : Fournir un buffer au périphérique.
 * @param vp   le périphérique virtio concerné
 * @param id   index de la file
 * @param bu   le buffer (pointeur sur les données/la place)
 * @param lg   la taille du buffer
 * @param fl   lecture/écriture (VRING_DESC_F_WRITE ou 0)
 * @return     le nombre de buffer effectivement fournis
 *
 * C'est effectivement le pointeur bu qui est fourni, donc l'appelant
 * ne doit pas le libérer !
 */
int  virtioFournirBuffer(VirtioPeripherique * vp,
			 uint16_t id,
			 void * bu, int lg,
			 uint16_t fl);


/**
 * @brief : Fournir un(e chaine de) buffer(s) au périphérique.
 *
 * @param fv   la file sur laquelle placer ce(s) buffer(s)
 * @param id   index de la file
 * @param bu   les buffers (tableau de pointeurs sur les données/la place)
 * @param lg   la taille des buffers
 * @param nb   le nombre de buffers
 * @param fl   lecture/écriture (VRING_DESC_F_WRITE ou 0)
 * @return     le nombre de buffers effectivement fournis
 *
 * C'est effectivement les pointeurs passés dans bu  qui sont fournis,
 * donc l'appelant ne doit pas les libérer !
 * S'il y a plusieurs buffers (nb > 1) c'est sous forme d'une chaîne
 * qu'ils sont fournis
 */
int virtioFournirBuffers(VirtioPeripherique * vp,
 			 uint16_t id,
			 void * bu[], int lg[], int nb,
			 uint16_t fl);


int virtioFileRecupererBuffers(VirtioFileVirtuelle * fv, void * bu[], int lg[], int nb);


/** En travaux !!
    
Reste à faire : une fonction de création des files et de leurs buffers 
puis convertir virtio-net à l'usage des fonctions ci dessous
puis  viriot-console,
puis supprimer virtioFournirBuffers  et virtioFileRecupererBuffers

 */


void virtioPeripheriqueInterdireInterruption(VirtioPeripherique *vp);
void virtioPeripheriqueAutoriserInterruption(VirtioPeripherique *vp);

void virtioFileInterdireInterruption(VirtioFileVirtuelle * fv);
void virtioFileAutoriserInterruption(VirtioFileVirtuelle * fv);


/****   Nouvelle API avec laquelle l'algo d'un pilote serait ****/

   /* Partie haute (handler d'interruption) Voir dans virtio-net.c virtioNetGestionInt  */

   // On lit le bit isr pour le remettre à zéro
   // Si la valeur lue est zéro, c'est qu'on est bien la cible de
   // l'interruption
   // On interdit alors les interruptions pour cette file et on programme

   /* la partie basse est fournie ci dessous */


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
 */
VirtioDescripteurBuffer * virtioFilePrendreBuffer(VirtioFileVirtuelle * fv);

/**
 * @brief Donner au périphérique la main sur un buffer.
 *
 * C'est la symétrique de la précédente ...
 */
void virtioFileDonnerBuffer(VirtioFileVirtuelle * fv, VirtioDescripteurBuffer * b);

/**
 * @brief Sortir un buffer de sa file virtuelle
 *
 * Le but de cette fonction est de garder trace d'un buffer qui a été
 * rendu par le périphérique, mais qu'on ne replace pas sur la liste
 * des disponibles (par exemple parce que l'on n'a pas immédiatement
 * de données à lui fournir).
 */  
void virtioFileLibererBuffer(VirtioFileVirtuelle *fv,
                             VirtioDescripteurBuffer *b);

/**
 * @brief Obtention d'un buffer "libre"
 *
 * Cette fonction renvoit un (descripteur de) buffer libre, au sens de
 * la fonction  virtioFileLibererBuffer, ou NULL s'il n'y en a pas.
 
 */
VirtioDescripteurBuffer * virtioFileBufferLibre(VirtioFileVirtuelle *fv);

/**
 * @brief Prévenir le périphérique que des buffers sont disponibles 
 *
 * WARNING : ne pas le faire si le périphérique ne le souhaite pas
 * (voir 2.4.1.4)
 */
void virtioFilePrevenir(VirtioFileVirtuelle * fv);

/**
 * @brief Partie basse générique d'un périphérique virtio 
 *
 * Cette fonction "générique" implante la partie basse pour un
 * périphérique qui utilise deux files, l'une en entrée, l'autre en
 * sortie (du point de vue du pilote). On peut supprimer l'une ou
 * l'autre si nécessaire.
 */
void virtioPartieBasseGenerique(VirtioFileVirtuelle * fve, VirtioFileVirtuelle * fvs);

/**
 * @brief Une file a-t-elle au moins un buffer utilisé ?
 *
 * Attention, ici utilisé s'entend au sens du périphérique, un tel
 * buffer est alors utilisable par le pilote
 */
booleen virtioFileBufferUtilise(VirtioFileVirtuelle * fv);

/**
 * @brief Quel est l'indice d'un buffer dans une file ?
 */
uint16_t virtioFileBufferIndice(VirtioFileVirtuelle *fv, VirtioDescripteurBuffer *b);

/**
 * @brief Le suivant dans une chaîne de buffers
 */
VirtioDescripteurBuffer *virtioBufferSuivant(VirtioFileVirtuelle *fv, VirtioDescripteurBuffer *b);

#ifdef MANUX_VIRTIO_AUDIT
/**
 * @brief Affichage de l état d'une file, à des fins de debug
 */
void virtioAfficherFile(VirtioFileVirtuelle * fv);
#endif // MANUX_VIRTIO_AUDIT

#endif
