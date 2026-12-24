/**
 * @file reseau/arp.c
 * @brief Implantation des fonctions ARP
 *                                                            (C) Chaput E. 2026
 */
#include "manux/buffer-reseau.h"
#include <manux/debug.h>
#include <manux/ethernet.h>
#include <arpa/inet.h>
#include <manux/ipv4.h>
#include <manux/interface-reseau.h>
#include <manux/virtio-net.h>
#include <manux/printk.h>
#include <manux/arp.h>
#include <manux/string.h>

 uint8_t monIP[] = {10, 0, 1, 2};
//uint8_t monIP[] = {192, 168, 56, 2};

 /**
  * @brief Comparer deux adresses IPv4
  */
static
booleen IPAdressesEgales(uint8_t *a1, uint8_t *a2)
{
   booleen result = TRUE;
   for (int i = 0; (i < 4) && result; i++) {
      result &= (a1[i] == a2[i]);
   }
   
   return result;
}

/**
 * @brief Réception d'une trame ARP (et réponse !)
 */
void arpRecevoir(BufferReseau *b)
{
   uint8_t a[6] = {0xFF};
   uint8_t d[4]; // L'adresse du demandeur
   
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

   if (((ntohs(ae->operation)) == ARP_OP_REQUEST) &&
       (IPAdressesEgales(adResCi, monIP))) {
      printkc("Je vais repondre !\n");
      memcpy(a, adMacEm, ae->lgLiaison);
      memcpy(d, adResEm, ae->lgReseau);
      
      ae->operation = htons(ARP_OP_REPLY);
      memcpy(adMacCi, a, ae->lgLiaison);
      memcpy(adResCi, d, ae->lgReseau);
      memcpy(adMacEm, b->interfaceReception->adresse, ae->lgLiaison);
      memcpy(adResEm, monIP, ae->lgReseau);

      memcpy(eh->adresseDest, adMacCi, ae->lgLiaison);
      memcpy(eh->adresseSrc, b->interfaceReception->adresse, ae->lgLiaison);

      b->taille = sizeof(EthernetEntete) + sizeof(ArpEntete) + ae->lgLiaison +
                  ae->lgReseau + ae->lgLiaison + ae->lgReseau;
      
      // On tente un envoi
      virtioNetEmettre(b->interfaceReception->prive, b, adMacCi);
   }
}

