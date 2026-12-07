/**
 * @file reseau/arp.c
   @brief Implantation des fonctions ARP
                                                              (C) Chaput E. 2026
*/
#include "manux/buffer-reseau.h"
#include <manux/debug.h>
#include <manux/ethernet.h>
#include <arpa/inet.h>
#include <manux/interface-reseau.h>
#include <manux/virtio-net.h>
#include <manux/printk.h>
#include <manux/arp.h>

#define IPV4_ADDR_LG 4

/**
 * @brief Réception d'une trame ARP (et réponse !)
 */
void arpRecevoir(BufferReseau *b)
{
   uint8_t a[6] = {0xFF};
   ArpEntete *ae = (ArpEntete *)b->enteteProtocole;
   EthernetEntete * eh = (EthernetEntete *)b->enteteLiaison;

   uint8_t * adMacEm;
   uint8_t * adResEm;
   
   uint8_t * adMacCi;
   uint8_t * adResCi;
   
   printkc("ARP recu : {H=%d, P=0x%x, Hl=%d, Pl=%d, op=%d\n",
           htons(ae->typeLiaison), htons(ae->typeReseau),
           ae->lgLiaison, ae->lgReseau, htons(ae->operation));
   printkc("   from %x:%x:%x:%x:%x:%x to %x:%x:%x:%x:%x:%x\n",
           eh->adresseSrc[0], eh->adresseSrc[1], eh->adresseSrc[2],
           eh->adresseSrc[3], eh->adresseSrc[4], eh->adresseSrc[5],
           eh->adresseDest[0], eh->adresseDest[1], eh->adresseDest[2],
           eh->adresseDest[3], eh->adresseDest[4], eh->adresseDest[5]);

   // Pour le moment on ne gère que IPv4/Ethernet
   if ((ae->lgLiaison != ETHERNET_ADDR_LG) || (ae->lgReseau != IPV4_ADDR_LG)) {
      printk_debug(DBG_KERNEL_ERREUR, "Trame ARP non geree.\n");
      bufferReseauLiberer(b);
      return;
   }
   adMacEm = b->donnees + sizeof(EthernetEntete) + sizeof(ArpEntete);
   adResEm = adMacEm + ae->lgLiaison;
   adMacCi = adResEm + ae->lgReseau;
   adResCi = adMacCi + ae->lgLiaison;

   printkc("   adResCi = %d.%d.%d.%d adResEm = %d.%d.%d.%d\n",
	   adResCi[0], adResCi[1], adResCi[2], adResCi[3],
	   adResEm[0], adResEm[1], adResEm[2], adResEm[3]);
   /*
   if (   ((htons(ae->operation)) == ARP_OP_REQUEST)
          && (ethernetAdressesEgales()) {
   }
   */

   ae->operation = ARP_OP_REPLY;
   
   // Pour le moment on est bête, on la renvoie telle quelle
   virtioNetEmettre(b->interfaceReception->prive, b, a);
}

