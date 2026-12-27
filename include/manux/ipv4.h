/**
 * @file include/manux/ipv4.h
   @brief Définition des fonctions IPv4
                                                              (C) Chaput E. 2026
*/
#ifndef __IPv4_DEF
#define __IPv4_DEF

#include <manux/buffer-reseau.h>
#include <manux/interface-reseau.h>

/**
 * @brief Longueur d'une adresse IPv4
 */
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
 * @brief Ajout d'un protocole au dessus de IPv4
 */
int iPv4AjouterProtocole(void);

/**
 * @brief Chercher une interface IPv4 en fonction de son nom
 */
IPv4Interface * iPv4InterfaceChercherParNom(char * nom);

/**
 * @brief Chercher une interface IPv4 en fonction de l'interface
 */
IPv4Interface * iPv4InterfaceChercherParInterfaceReseau(ReseauInterface *i);

/**
 * @brief Réception et traitement d'un paquet IPv4
 *
 *   Le buffer réseau doit être correctement construit, c'est-à-dire que
 * le champ enteteProtocole doit pointer sur l'entête IPv4, et
 * l'interface de réception doit être correcte.
 *   C'est iPv4RecevoirPaquet qui détruira le buffer (ou elle le fera
 * passer à une autre fonction qui devra le détruire).
 */
void iPv4RecevoirPaquet(BufferReseau *b);

#endif
