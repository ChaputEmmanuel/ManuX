/**
 * @file reseau/arp.c
 * @brief Implantation des fonctions ARP
 *                                                            (C) Chaput E. 2026
 */
#include <manux/buffer-reseau.h>
#include <manux/debug.h>
#include <manux/ethernet.h>
#include <arpa/inet.h>
#include <manux/ipv4.h>
#include <manux/interface-reseau.h>
#include <manux/virtio-net.h>
#include <manux/printk.h>
#include <manux/arp.h>
#include <manux/string.h>

/**
 * @brief Structure d'un message pour de l'Ipv4/ethernet
 */
typedef struct _ArpEthIPv4Msg {
   uint8_t ethernetDemandeur[ETHERNET_ADDR_LG];
   uint8_t iPv4Demandeur[IPV4_ADDR_LG];
   uint8_t ethernetCible[ETHERNET_ADDR_LG];
   uint8_t iPv4Cible[IPV4_ADDR_LG];
} ArpEthIPv4msg;
  
 /**
  * @brief Comparer deux adresses IPv4
  */
static
booleen iPv4AdressesEgales(uint8_t *a1, uint8_t *a2)
{
   booleen result = TRUE;
   for (int i = 0; (i < 4) && result; i++) {
      result &= (a1[i] == a2[i]);
   }
   printkc("\n");
   return result;
}

/**
 * @brief Affichage d'une trame ARP via printkc
 */
[[maybe_unused]]
static
void aRPAfficherMessage(BufferReseau *b)
{
   ArpEntete *ae = (ArpEntete *)b->enteteProtocole;
   EthernetEntete * eh = (EthernetEntete *)b->enteteLiaison;

   uint8_t * adMacEm;
   uint8_t * adResEm;   
   uint8_t * adMacCi;
   uint8_t * adResCi;

   printkc("ARP recu : {H=%d, P=0x%x, Hl=%d, Pl=%d, op=%d\n",
           ntohs(ae->typeLiaison), ntohs(ae->typeReseau), ae->lgLiaison,
           ae->lgReseau, ntohs(ae->operation));
   printkc("   from %x:%x:%x:%x:%x:%x to %x:%x:%x:%x:%x:%x\n",
           eh->adresseSrc[0], eh->adresseSrc[1], eh->adresseSrc[2],
           eh->adresseSrc[3], eh->adresseSrc[4], eh->adresseSrc[5],
           eh->adresseDest[0], eh->adresseDest[1], eh->adresseDest[2],
           eh->adresseDest[3], eh->adresseDest[4], eh->adresseDest[5]);

   adMacEm = b->donnees + sizeof(EthernetEntete) + sizeof(ArpEntete);
   adResEm = adMacEm + ae->lgLiaison;
   adMacCi = adResEm + ae->lgReseau;
   adResCi = adMacCi + ae->lgLiaison;

   printkc("   @dst %x%x:%x%x:%x%x:%x%x:%x%x:%x%x @src "
           "%x%x:%x%x:%x%x:%x%x:%x%x:%x%x\n",adMacCi[0] /
               16,
           adMacCi[0] % 16, adMacCi[1] / 16, adMacCi[1] % 16, adMacCi[2] / 16,
           adMacCi[2] % 16, adMacCi[3] / 16, adMacCi[3] % 16, adMacCi[4] / 16,
           adMacCi[4] % 16, adMacCi[5] / 16, adMacCi[5] % 16, adMacEm[0] / 16,
           adMacEm[0] % 16, adMacEm[1] / 16, adMacEm[1] % 16, adMacEm[2] / 16,
           adMacEm[2] % 16, adMacEm[3] / 16, adMacEm[3] % 16, adMacEm[4] / 16,
           adMacEm[4] % 16, adMacEm[5] / 16, adMacEm[5] % 16);

   printkc("   adResCi = %d.%d.%d.%d adResEm = %d.%d.%d.%d\n",
	   adResCi[0], adResCi[1], adResCi[2], adResCi[3],
	   adResEm[0], adResEm[1], adResEm[2], adResEm[3]);
}
  
/**
 * @brief Réception d'une trame ARP (et réponse !)
 */
void arpRecevoir(BufferReseau *b)
{
   // Les adresses du demandeur  
   uint8_t macDem[ETHERNET_ADDR_LG] = {0xFF};
   uint8_t resDem[IPV4_ADDR_LG];

   // L'entête ARP
   ArpEntete       *ae  = (ArpEntete *)b->enteteProtocole;

   // Pour de l'IPv4
   IPv4Interface * i; // L'interface 
   ArpEthIPv4msg  * msg = (ArpEthIPv4msg *)(((void *) ae) + sizeof(ArpEntete));

   // Pour le moment on ne gère que IPv4/Ethernet
   if ((ae->typeLiaison != ntohs(1)) || (ae->typeReseau != ntohs(0x0800)) ||
       (ae->lgLiaison != ETHERNET_ADDR_LG) || (ae->lgReseau != IPV4_ADDR_LG)) {
     printk_debug(DBG_KERNEL_ERREUR, "Trame ARP (%x/%x/%x/%x) non geree.\n",
                  ntohs(ae->typeLiaison), ntohs(ae->typeReseau),
                  ae->lgLiaison, ae->lgReseau);
      bufferReseauLiberer(b);
      return;
   }

   // Quelle est l'interface IP de réception
   i = iPv4InterfaceChercherParInterfaceReseau(b->interfaceReception);
   assert(i != NULL); // WARNING a gérer
   assert(i->interfaceReseau == b->interfaceReception); // WARNING a gérer

   // Si c'est une requête dont on est la cible, on répond
   if (((ntohs(ae->operation)) == ARP_OP_REQUEST) &&
       (iPv4AdressesEgales(msg->iPv4Cible, i->adresse))) {
      
      // On note les adresses MAC et réseau du demandeur
      memcpy(macDem, msg->ethernetDemandeur/*adMacEm*/, ae->lgLiaison);
      memcpy(resDem, msg->iPv4Demandeur/*adResEm*/, ae->lgReseau);

      // Construction du message de réponse
      ae->operation = htons(ARP_OP_REPLY);

      // La cible est la machine qui demandait
      memcpy(msg->ethernetCible, macDem, ETHERNET_ADDR_LG);
      memcpy(msg->iPv4Cible, resDem, IPV4_ADDR_LG);

      // Je suis le "demandeur"
      memcpy(msg->ethernetDemandeur, i->interfaceReseau->adresse,
             ETHERNET_ADDR_LG);
      memcpy(msg->iPv4Demandeur, i->adresse, IPV4_ADDR_LG);
      
      // La taille totale à transmetttre
      b->taille = sizeof(EthernetEntete) + sizeof(ArpEntete) + ae->lgLiaison +
                  ae->lgReseau + ae->lgLiaison + ae->lgReseau;
      
      // On tente un envoi
      virtioNetEmettre(b->interfaceReception->prive, b, msg->ethernetCible);
   }
}

