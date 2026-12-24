/**
 * @file : noyau/main.c
 * @brief : Un exemple de début de noyau.
 *
 * J'intègre à peu près tout dans ce noyau, donc régulièrement il ne
 * compile pas ou ne fonctionne pas.
 *                                                     (C) Manu Chaput 2000-2026
 **/

#include <manux/config.h>
#include <manux/bootloader.h>
#include <manux/registre.h>
#include <manux/errno.h>
#include <manux/console.h>
#include <manux/clavier.h>
#include <manux/tache.h>
#include <manux/horloge.h>        // initialiserHorloge
#include <manux/scheduler.h>
#include <manux/interruptions.h>
#include <manux/io.h>
#include <manux/segment.h>
#include <manux/memoire.h>
#include <manux/stdlib.h>
#include <manux/kmalloc.h>
#include <manux/atomique.h>
#include <manux/exclusion-mutuelle.h>
#include <manux/appelsysteme.h>
#include <manux/pci.h>
#include <manux/reseau.h>
#include <manux/ipv4.h>
#include <manux/ramdisk.h>
#include <manux/printk.h>
#include <manux/debug.h>
#include <manux/limites.h>
#include <manux/pagination.h>
#include <manux/journal.h>
#include <manux/fichier.h>
#include <manux/virtio-net.h>
#include <manux/virtio-console.h>
#include <manux/logo.h>

void startManuX(void);  // WARNING faire un include ?
extern void init(void); // Faire un init.h

// Pour manipuler la console virtuelle comme un fichier
INoeud iNoeudVirtioConsole;
Fichier fichierVirtioConsole;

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

   // Initialisation du journal
   printk_debug(DBG_KERNEL_START, "Initialisation du journal ...\n");
   journalInitialiser();

   // Initialisation du bootloader : infoSysteme, cmdLine, ...
   printk_debug(DBG_KERNEL_START, "Initialisation du bootloader ...\n");
   bootloaderInitialiser();

   // Initialisation de la gestion des pages mémoire (utilise le
   // bootloader)
   printk_debug(DBG_KERNEL_START, "Initialisation memoire ...\n");
   initialiserMemoire(infoSysteme.memoireDeBase,
		      infoSysteme.memoireEtendue);

   // Affichage de la mémoire disponible 
   printk_debug(DBG_KERNEL_START, "Memoire : %d + %d Ko\n",
		infoSysteme.memoireDeBase,
		infoSysteme.memoireEtendue);
   
   // Initialisation des descripteurs de segments
   initialiserGDT();

   // Initialisation de la table des interruptions
   initialiserIDT();   

   // Initialisation de la pagination
   printk_debug(DBG_KERNEL_START, "Initialisation pagination ...\n");
   initialiserPagination(infoSysteme.memoireEtendue);

   // Initilisation du système kmalloc
   printk_debug(DBG_KERNEL_START, "Initialisation de kmalloc ...\n");
   kmallocInitialisation();

   // Initialisation du registre (utilise kmalloc)
   printk_debug(DBG_KERNEL_START, "Initialisation du registre ...\n");
   registreSystemeInitialiser();

   // Analyse de la ligne de commande (utilise le registre si présent)
   bootloaderLireLigneCmd();

   // Initialisation du système de debug
   //   printk_debug(DBG_KERNEL_START, "Initialisation du debug ...\n");
   debugInitialiser();

   // Initialisation de la table des appels système
   printk_debug(DBG_KERNEL_START, "Initialisation appels systeme ...\n");
   initialiserAppelsSysteme();

   // Initialisation de la gestion des systèmes de fichiers
   printk_debug(DBG_KERNEL_START, "Initialisation du systeme de fichiers ...\n");
   sfInitialiser();

   // Initialisation du clavier
   printk_debug(DBG_KERNEL_START, "Initialisation du clavier ...\n");
   initialiserClavier();

   // Initialisation de la gestion des processus
   printk_debug(DBG_KERNEL_START, "Initialisation du scheduler ...\n");
   initialiserScheduler();

   printk_debug(DBG_KERNEL_START, "Initialisation de l'horloge ...\n");
   initialiserHorloge();

   // On initialise le sous-système réseau
   printk_debug(DBG_KERNEL_START, "Initialisation du reseau ...\n");
   reseauInitialiser();
   
   /*
   printk_debug(DBG_KERNEL_START, "Initialisation de virtio console ...\n");
   if (virtioConsoleInitialisation(&iNoeudVirtioConsole) == ESUCCES) {
      fichierOuvrir(&iNoeudVirtioConsole, &fichierVirtioConsole, O_WRONLY, 0);
      journalAffecterFichier(&fichierVirtioConsole);
   }
   */
   // Initialisation du bus PCI
   printk_debug(DBG_KERNEL_START, "Initialisation du bus PCI ...\n");
   PCIEnumerationDesEquipements();

   // Le pilote réseau virtio
   printk_debug(DBG_KERNEL_START, "Initialisation de virtio net ...\n");
   if (virtioNetInit() != ESUCCES) {
      printk_debug(DBG_KERNEL_START, "Impossible d'initialiser periph reseau ...\n");
   }

   // On peut maintenant initialiser IPv4
   printk_debug(DBG_KERNEL_START, "Initialisation de IPv4 ...\n");
   iPv4Initialiser();

   // On va maintenant faire de la tâche en cours une tâche "banale"
   printk_debug(DBG_KERNEL_START, "On se dote d'une console\n");
   tacheSetConsole(tacheEnCours, creerConsoleVirtuelle());

   // On passe dans userland
   printk_debug(DBG_KERNEL_START, "On part chez init ...\n");

#if !defined(MANUX_REENTRANT) && defined(MANUX_EXCLUSION_MUTUELLE)
   tacheDansLeNoyau = 0;
   exclusionMutuelleSortir(&verrouGeneralDuNoyau);
#endif

   init();
}   /* startManuX */


