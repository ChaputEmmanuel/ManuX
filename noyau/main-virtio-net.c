/**
 * @file main-acces-concurrent.c
 * @brief Un exemple pitoyable de début de noyau.
 *
 *                                                     (C) Manu Chaput 2000-2026
 */
#include <manux/config.h>
#include <manux/bootloader.h>
#include <manux/registre.h>
#include <manux/errno.h>
#include <manux/debug.h>      // A virer j'espère !
#include <manux/clavier.h>
#include <manux/console.h>
#include <manux/kmalloc.h>    // Pour l'initialisation
#include <manux/printk.h>
#include <manux/memoire.h>
#include <manux/pagination.h>
#include <manux/pci.h>
#include <manux/reseau.h>
#include <manux/virtio-net.h>
#include <manux/logo.h>

void startManuX(void);  // WARNING faire un include ?

void startManuX(void)
{
   // Initialisation de la console
   consoleInitialisation();
   printk(logoManuXTexte());

#if MANUX_ARCH == i386
   union {
      uint32_t registres[3];
      char     caracteres[13];
   } descriptionProc;

   // Lecture du nom du processeur
   descriptionProcesseur(0, descriptionProc.registres);
   descriptionProc.caracteres[12] = 0;

   // Affichage d'un premier message
   printk("ManuX 32 bits a votre service sur un '%s' ...\n",
		descriptionProc.caracteres);
#endif
#ifdef MANUX_CONSOLES_VIRTUELLES
   printk("\n                                              (ESC pour basculer entre consoles)\n");
#endif
  
   // Récupération des informations depuis le bootloader
   printk_debug(DBG_KERNEL_START, "Initialisation du bootloader ...\n");
   bootloaderInitialiser();

   // Gestion globale de la mémoire
   printk_debug(DBG_KERNEL_START, "Initialisation memoire ...\n");
   initialiserMemoire(infoSysteme.memoireDeBase,
		      infoSysteme.memoireEtendue);

   // Affichage de la mémoire disponible 
   printk_debug(DBG_KERNEL_START, "Memoire : %d + %d Ko\n",
		infoSysteme.memoireDeBase,
		infoSysteme.memoireEtendue);
   
   // Initilisation des descripteurs de segments
   printk_debug(DBG_KERNEL_START, "Initialisation de la GDT ...\n");
   initialiserGDT();

   // Initialisation de la table des interruptions
   initialiserIDT();

   // Initialisation de l'allocateur généraliste
   kmallocInitialisation();

   // Initialisation du registre (utilise kmalloc)
   printk_debug(DBG_KERNEL_START, "Initialisation du registre ...\n");
   registreSystemeInitialiser();

   // Analyse de la ligne de commande
   bootloaderLireLigneCmd();
   
   // Initialisation du clavier
   initialiserClavier();
   printk_debug(DBG_KERNEL_START, "Clavier initialise\n");

   // Initialisation de la gestion des processus
   printk_debug(DBG_KERNEL_START, "Initialisation du scheduler ...\n");
   initialiserScheduler();
   tacheSetConsole(tacheEnCours, creerConsoleVirtuelle());

   // On a besoin de l'horloge pour l'ordonnanceur
   printk_debug(DBG_KERNEL_START, "Initialisation de l'horloge ...\n");
   initialiserHorloge();

   // On initialise le sous-système réseau
   printk_debug(DBG_KERNEL_START, "Initialisation du reseau ...\n");
   reseauInitialiser();

   // Initialisation du bus PCI 
   printk_debug(DBG_KERNEL_START, "Initialisation du bus PCI ...\n");
   PCIEnumerationDesEquipements();
   printk_debug(DBG_KERNEL_START, "Bus PCI initialise ...\n");

   printk_debug(DBG_KERNEL_START, "Initialisation de virtio net ...\n");
   if (virtioNetInit() != ESUCCES) {
      printk_debug(DBG_KERNEL_START, "Impossible d'initialiser periph reseau ...\n");
   }

   printk_debug(DBG_KERNEL_START, "C'est parti mon kiki ...\n");
   //   virtioNetTestDeuxiemeEmission();

   while(1) {};
}   /* _startManuX */


