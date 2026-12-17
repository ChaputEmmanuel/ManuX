/**
 * @file reseau/interface-reseau.c
 * @brief Implantation des interfaces réseau
 *
 *                                                                  (C) Manu Chaput 2025
 */
#include <manux/interface-reseau.h>
#include <manux/kmalloc.h>

/**
 * @brief Une liste d'interfaces
 */
typedef struct _CelluleReseauInterface {
   ReseauInterface                * br;
   struct _CelluleReseauInterface * suivant;
} CelluleReseauInterface;
  
typedef struct _ListeReseauInterface {
   CelluleReseauInterface * premier;
   CelluleReseauInterface * dernier;
} ListeReseauInterface;

/**
 * @brief La liste des interfaces réseau sur le système
 */
//static ListeReseauInterface * lesInterfacesRéseau;

void reseauEnregistrerPilote(ReseauPilote * p)
{
   (void) p;
}

/**
 * @brief Initialisation d'une interface
 */
void interfaceReseauInitialiser(ReseauInterface * i)
{
   i->nbReceptions =0;
   i->nbEmissions = 0;
   i->receptionEnAttente = FALSE;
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
      c->br = b;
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
