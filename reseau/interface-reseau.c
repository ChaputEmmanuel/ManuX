/**
 * @file reseau/interface-reseau.c
 * @brief Implantation des interfaces réseau
 *
 *                                                             (C) Manu Chaput 2025-2026
 */
#include <manux/printk.h>   // printkc
#include <manux/string.h>
#include <manux/interface-reseau.h>

#ifdef MANUX_VIRTIO_NET
#   include <manux/virtio-net.h>
#endif
#ifdef MANUX_KMALLOC
#   include <manux/kmalloc.h>
#endif

/**
 * @brief Une liste d'interfaces
 */
typedef struct _CelluleReseauInterface {
   ReseauInterface                * ir;
   struct _CelluleReseauInterface * suivant;
} CelluleReseauInterface;
  
typedef struct _ListeReseauInterface {
   CelluleReseauInterface * premier;
   CelluleReseauInterface * dernier;
} ListeReseauInterface;

#ifdef MANUX_KMALLOC
/**
 * @brief La liste des interfaces réseau sur le système
 */
ListeReseauInterface * lesInterfacesReseau = NULL;
#else
/**
 * @brief Sans kmalloc, on a un tableau des interfaces
 */
ReseauInterface interfacesReseau[MANUX_RESEAU_NBMAX_INTERFACES];
uint8_t nbInterfacesReseau =0;
#endif

void reseauEnregistrerPilote(ReseauPilote * p)
{
   (void) p;
}

/**
 * @brief Création d'une interface
 */
ReseauInterface *interfaceReseauCreer(void)
{
   ReseauInterface * result = NULL;

#ifdef MANUX_KMALLOC
   // Si on a kmalloc, on alloue une interface qu'on met dans la liste
   result = (ReseauInterface *) kmalloc(sizeof(ReseauInterface));
   if (result != NULL) {
      listeReseauInterfaceInserer(lesInterfacesReseau, result);
   }
#else
   // Sans kmalloc, on prend une nouvelle place dans le tableau
   if (nbInterfacesReseau < MANUX_RESEAU_NBMAX_INTERFACES) {
      result = &(InterfacesReseau[nbInterfacesReseau++]);
   }
#endif

   if (result != NULL) {
      memset(result, 0, sizeof(ReseauInterface));
   }
   return result;
}

/**
 * @brief Exécution des parties basses de réception de trames
 */
void interfacesReseauTraiterPartiesBasses(void)
{
   ReseauInterface * i;

   // On parcourt la liste des interfaces et on invoque la fonction de
   // réception pour toutes celles qui ont au moins une réception en
   // attente 
#ifdef MANUX_KMALLOC
   for (CelluleReseauInterface *c = lesInterfacesReseau->premier;
        c != NULL;
        c = c->suivant) {
      i = c->ir;
      if (i->receptionEnAttente) {
         i->recevoirTrame(i);
      }     
   }
#else
   for (int n = 0; n < nbInterfacesReseau; n++) {
      i = interfacesReseau[n];
      if (i->receptionEnAttente) {
         i->recevoirTrame(i);
      }
   }
#endif
}

/**
 * @brief Afficher l'état d'une interface avec printkc
 */
void reseauAfficherInterface(ReseauInterface *i)
{
#ifdef MANUX_VIRTIO_NET
   VirtioReseau * vr;
#endif

   printkc("%s : %d out %d in\n", i->nom,
	i->nbEmissions, i->nbReceptions);
   if (i->lgAdresse) {
     printkc("        Addr ");
         for (int a = 0; a < i->lgAdresse; a++) {
            printkc("%2x", i->adresse[a]);
	    if (a<i->lgAdresse - 1){printkc(":");}
         }
         printkc("\n");
      }

#ifdef MANUX_VIRTIO_NET
      if (i->pilote == virtioPiloteReseau) {
	vr = (VirtioReseau *)i->prive;
        printkc("        Inter : %d\n",
		virtioReseauNbIT(vr));
      }
#endif
}

/**
 * @brief Affichage de l'état des interfaces via printkc
 */
void reseauAfficherInterfaces(void)
{
#ifdef MANUX_KMALLOC
   for (CelluleReseauInterface *c = lesInterfacesReseau->premier; c != NULL;
        c = c->suivant) {
      reseauAfficherInterface(c->ir);
   }
#else   
   for (int n = 0; n < nbInterfacesReseau; n++) {
      reseauAfficherInterface(interfacesReseau[n]);
   }

      // A faire : afficher les files
#endif // MANUX_KMALLOC
}


/**
 * @brief Création d'une liste vide de buffers réseau
 */
ListeReseauInterface * listeReseauInterfaceCreer(void)
{
   ListeReseauInterface * result = (ListeReseauInterface *)kmalloc(sizeof(ListeReseauInterface));

   if (result) {
      result->premier = NULL;
      result->dernier = NULL;
   };
   
   return result;
}

/**
 * @brief Une liste de buffers est-elle vide ?
 */
int listeReseauInterfaceVide(ListeReseauInterface * l)
{
   return ((l == NULL) || (l->premier == NULL));
}

/**
 * @brief Insertion d'un buffer réseau à la fin d'une liste
 */
int listeReseauInterfaceInserer(ListeReseauInterface * l, ReseauInterface * b)
{ 
   CelluleReseauInterface * c = (CelluleReseauInterface *)kmalloc(sizeof(CelluleReseauInterface));

   if (c) {
      c->ir = b;
      c->suivant = NULL;
      if (l->dernier != NULL) {
         l->dernier->suivant = c;
      }
      l->dernier = c;
      if (l->premier == NULL) {
         l->premier = c;
      }
#ifdef MANUX_RESEAU_AUDIT
      l->nbBuffersCumul++;
#endif 
      return 1;
   } else {
      return 0;
   }
}

/**
 * @brief Trouver une interface par son nom
 */
ReseauInterface *reseauInterfaceChercherParNom(char *nom)
{
   ReseauInterface *result = NULL;

   for (CelluleReseauInterface *c = lesInterfacesReseau->premier;
        (c != NULL) && (result == NULL); c = c->suivant) {
     printkc("%s vs %s \n", nom, c->ir->nom);
      if (strcmp(nom, c->ir->nom) == 0) {
         result = c->ir;
      }
   }
   return result;
}
