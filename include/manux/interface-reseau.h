/**
 * @file reseau/reseau.c
 * @brief Implantation des éléments principaux du sous système réseau
 *
 *                                                                  (C) Manu Chaput 2025
 */
#ifndef MANUX_RESEAU_INTERFACE
#define MANUX_RESEAU_INTERFACE

#include <manux/buffer-reseau.h>
#ifdef MANUX_KMALLOC
#   include <manux/kmalloc.h>
#endif

#define MANUX_ADRESSE_MAC_LG_MAX 6
#define MANUX_RES_INT_NOM_LG_MAX 16

/**
 * @brief Description d'un pilote d'interface réseau
 */
typedef struct _ReseauInterface ReseauInterface;
typedef struct _ReseauPilote {
   char *nom;
   int nb;   // Le nombre d'interfaces
   int (*emettre)(ReseauInterface i, BufferReseau * b);
} ReseauPilote;

/**
 * @brief Définition d'une interface réseau générale
 *
 * WARNING à cacher dans le .c si possible
 */
typedef struct _ReseauInterface {
   ReseauPilote * pilote;
   void * prive;
   char nom[MANUX_RES_INT_NOM_LG_MAX];
  
   // La fonction suivante constitue la partie basse de la réception
   // d'une trame sur l'interface
   void (* recevoirTrame)(ReseauInterface *);
   uint32_t receptionEnAttente; // Pas booleen car atomique
  
   // Une interface peut avoir une adresse (eg Ethernet) de longueur
   // lgAdresse 
   uint8_t adresse[MANUX_ADRESSE_MAC_LG_MAX];
   int lgAdresse;  // 0 si pas d'adresse

   // S'il y a une adresse (lgAdresse > 0), il put y avoir une adresse
   // de diffusion
   uint8_t adresseDiffusion[MANUX_ADRESSE_MAC_LG_MAX];

   // Quelques stats
   uint32_t nbReceptions;
   uint32_t nbEmissions;
} ReseauInterface;

/**
 * @brief
 */
void reseauEnregistrerPilote(ReseauPilote * p);

/**
 * @brief Création d'une interface
 */
ReseauInterface * interfaceReseauCreer(void);

/**
 * @brief Émission d'une trame via une interface réseau
 *
 * Le buffer b doit être initialisé et contenir tout ce concerne les
 * couches supérieures à la couche liaison. L'adresse du destinataire
 * est passée en paramètre.
 */
int reseauInterfaceEmettre(ReseauInterface * i,
			   BufferReseau * b,
			   uint8_t * adresse);
/**
 * @brief Trouver une interface par son nom
 */
ReseauInterface * reseauInterfaceChercherParNom(char * nom);

/**
 * @brief Exécution des parties basses de réception de trames
 */
void interfacesReseauTraiterPartiesBasses(void);

/**
 * @brief Afficher l'état d'une interface avec printkc
 */
void reseauAfficherInterface(ReseauInterface *i);

/**
 * @brief Affichage de l'état des interfaces via printkc
 */
void reseauAfficherInterfaces(void);

#ifndef MANUX_KMALLOC

// Sans kmalloc, on va gérer les interfaces dans un tableau
#ifndef MANUX_RESEAU_NBMAX_INTERFACES 
#   define  MANUX_RESEAU_NBMAX_INTERFACES 8
#endif

/**
 * @brief Tableau des interfaces réseau du système
 */
exern ReseauInterface * interfacesReseau[MANUX_RESEAU_NBMAX_INTERFACES];
extern int nbInterfacesReseau = 0;

#else

// Si on a kmalloc, on va gérer des listes d'interfaces

typedef struct _ListeReseauInterface ListeReseauInterface;

/**
 * @brief Création d'une liste vide de buffers réseau
 */
ListeReseauInterface * listeReseauInterfaceCreer(void);

/**
 * @brief Insertion d'une interface à la fin d'une liste
 */
int listeReseauInterfaceInserer(ListeReseauInterface * l, ReseauInterface * b);

/**
 * @brief Une liste de buffers est-elle vide ?
 */
int listeReseauInterfaceVide(ListeReseauInterface * l);

/**
 * @brief La liste des interfaces réseau
 */
extern ListeReseauInterface * lesInterfacesReseau;

#endif // MANUX_KMALLOC


#endif
