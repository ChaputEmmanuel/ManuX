/**
 * @file include/manux/ipv4.h
   @brief Définition des fonctions IPv4
                                                              (C) Chaput E. 2026
*/
#ifndef __IPv4_DEF
#define __IPv4_DEF

#include <manux/interface-reseau.h>

#define IPV4_ADDR_LG 4

/**
 * @brief Définition d'une interface IP
 */
typedef struct _iPv4Interfacee {
   ReseauInterface *interfaceReseau;
   uint8_t adresse[4]; //< Une seule pour le moment
} IPv4Interface;


/**
 * @brief Initialisation du système IPv4
 */
void iPv4Initialiser(void);

/**
 * @brief Création d'une interface IPv4
 */
void iPv4CreerInterface(char * nom);

#ifdef MANUX_REGISTRE
/**
 * @brief Attribution de l'adresse d'une interface IPv4
 *
 * Cette fonction est définie pour être utilisée avec le registre
 */
void ipV4InterfaceDefinirAdresse(IPv4Interface *i, char *a);

#endif // MANUX_REGISTRE


#endif
