/**
 * @file reseau/ipv4.c
 * @brief implantation des fonctions de base de IPv4
 *                                                            (C) Chaput E. 2026 
 */
#include <manux/buffer-reseau.h>
#include <manux/ipv4.h>
#include <manux/debug.h>
#include <manux/string.h>
#include <manux/stdlib.h>  // atoi
#ifdef MANUX_REGISTRE
#   include <manux/registre.h>
#endif

/**
 * @brief Les interfaces IPv4 du système
 *
 * WARNING : faire une liste chaînée
 */
#ifndef MANUX_NB_MAX_IPV4
#   define MANUX_NB_MAX_IPV4 8
#endif

/**
 * @brief Tableau des interfaces configurées
 */
static IPv4Interface iPv4Interfaces[MANUX_NB_MAX_IPV4];
static uint8_t iPv4NbInterfaces = 0;

/**
 * @brief Affectation de l'adresse d'une interface IPv4
 */
static 
void iPv4InterfaceChangerAdresse(void * i, char * adresse)
{
   IPv4Interface * ifIPv4 = (IPv4Interface *) i;
   char *fin;

   printk_debug(DBG_KERNEL_IPV4, "Adresse s de %s : %s\n", ifIPv4->interfaceReseau->nom, adresse);

   // On lit une adresse IPv4 sous la forme a.b.c.d en décimal
   for (int n = 0; (n < IPV4_ADDR_LG) && (*adresse); n++) {
      // On fait pointer 'fin' sur le prochain point ou la fin de la
      // chaine
      for (fin = adresse; ((*fin != 0) && (*fin != '.')); fin++) {}
      // On peut alors lire un entier
      ifIPv4->adresse[n] = atoi(adresse);
      // On se positionne après le point
      if (*fin != 0) {adresse = ++fin;}
   }

   printk_debug(DBG_KERNEL_IPV4, "Adresse d de %s: %d.%d.%d.%d\n", ifIPv4->interfaceReseau->nom,
	   ifIPv4->adresse[0], ifIPv4->adresse[1], ifIPv4->adresse[2], ifIPv4->adresse[3]);
}

/**
 * @brief Création d'une interface IPv4 associée à une interface
 * réseau (dont le nom est passé en paramètre).
 *
 * L'interface ne doit pas exister, elle est créée à l'occasion
 * Cette fonction est définie pour être utilisée avec le registre.
 * L'adresse doit être sous la forme d'une chaîne de caractères.
 */
static
void iPv4CreerInterface(char *nomInterface)
{
   IPv4Interface * ifIPv4;
   ReseauInterface *interfaceReseau;

   printk_debug(DBG_KERNEL_IPV4, "Creation de l'interface %s\n", nomInterface);
   
   // Si on est au nombre max, on arrête
   if (iPv4NbInterfaces >= MANUX_NB_MAX_IPV4) {
      return;
   }

   // On cherche l'interface réseau correspondante
   interfaceReseau = reseauInterfaceChercherParNom(nomInterface);

   // Si elle n'existe pas, on abandonne
   if (interfaceReseau == NULL) {
      printk_debug(DBG_KERNEL_IPV4, "Interface %s inconnue\n", nomInterface);
      return;
   }
 
   // On crée donc une nouvelle interface IPv4
   ifIPv4 = iPv4Interfaces + iPv4NbInterfaces++;

   // On l'initialise 
   memset(ifIPv4, 0, sizeof(IPv4Interface));
   ifIPv4->interfaceReseau = interfaceReseau;

#ifdef MANUX_REGISTRE
   // On utilise le registre pour éventuellement changer l'adresse 
   registreSystemeAffecterParametre(NULL, ifIPv4, iPv4InterfaceChangerAdresse,
                                    "reseau", "ipv4",
				    ifIPv4->interfaceReseau->nom ,"@", NULL);  
#endif
}

// Le registre peut nous fournir une liste d'interfaces à configurer
#ifdef MANUX_REGISTRE
char interfacesString[1024];
#endif

#ifdef MANUX_REGISTRE
/**
 * @brief Handler de la mise-à-jour de la chaîne définissant les
 * interfaces IPv4
 *
 * WARNING : pour le moment, je fais une POC et donc je vais gérer une
 * unique interface
 */
static
void iPv4MAJListeInterfaces(void *prive, char *chaine)
{
   (void)prive; // Pas de donnée privée

   printk_debug(DBG_KERNEL_IPV4, "Ajout des interfaces : \"%s\"\n", chaine);

   char * nom = chaine;

   iPv4CreerInterface(nom);
}
#endif // MANUX_REGISTRE

/**
 * @brief Chercher une interface IPv4 en fonction de son nom
 */
IPv4Interface * iPv4InterfaceChercherParNom(char * nom)
{
   IPv4Interface * result = NULL;

   for (int n=0 ; ((n<iPv4NbInterfaces) && (result == NULL)); n++) {
      if (strcmp(nom, iPv4Interfaces[n].interfaceReseau->nom) == 0) {
         result = &(iPv4Interfaces[n]);
      }
   }
   return result;
}

/**
 * @brief Chercher une interface IPv4 en fonction de l'interface
 */
IPv4Interface * iPv4InterfaceChercherParInterfaceReseau(ReseauInterface *i)
{
   IPv4Interface * result = NULL;

   for (int n=0 ; ((n<iPv4NbInterfaces) && (result == NULL)); n++) {
      if (i == iPv4Interfaces[n].interfaceReseau) {
         result = &(iPv4Interfaces[n]);
      }
   }
   return result;
}

/**
 * @brief Initialisation du système IPv4
 */
void iPv4Initialiser(void)
{

#ifdef MANUX_REGISTRE
   // On va aller chercher la liste des interfaces dans le registre
   registreSystemeAffecterParametre(NULL, interfacesString, iPv4MAJListeInterfaces,
                                    "reseau", "ipv4", "interfaces", NULL);  
#endif
}
