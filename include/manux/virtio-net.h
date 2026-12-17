/**
 * @file virtio-net.h
 *                                                       (C) E. Chaput 2022-2026
 */
#ifndef VIRTIO_NET_DEF
#define VIRTIO_NET_DEF

#include <manux/virtio.h>
#include <manux/interface-reseau.h>
#include <manux/buffer-reseau.h>

/**
 * @brief Déclaration de notre pilote
 */
extern ReseauPilote * virtioPiloteReseau;

typedef struct VirtioReseau_t VirtioReseau;

/**
 * @brief Initialisation des périphériques
 *
 * Cette fonction est sensée chercher toutes les interfaces réseaux
 * virtio et les configurer. Pour le moment elle n'en gère qu'une !
 */
int virtioNetInit(void);

/**
 * @brief Émission d'une trame via une interface ...
 */
void virtioNetEmettre(VirtioReseau *vr, BufferReseau *b, uint8_t *adresse);

/**
 * @brief  Consulter le nombre d'IT reçues
 */
int virtioReseauNbIT(VirtioReseau * vr);

#endif
