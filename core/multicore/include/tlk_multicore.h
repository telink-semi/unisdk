#ifndef TLK_INCLUDE_DRIVERS_MULTICORE_H_
#define TLK_INCLUDE_DRIVERS_MULTICORE_H_

#if TLK_IS_DISABLED(CONFIG_TLK_MULTICORE_USE_SLAVE_CORES)
#warning No slave core is enabled in the Build Config: tlk_multicore_start() is not linked.
#endif

/**
 * @brief Start the second CPU core of a multi-core SoC (e.g. TL322X: the N22, from the D25).
 *
 * The core runs its own image, stored in the same flash: built for that core (CPU= in its
 * Makefile, CONFIG_TLK_CPU) and flashed at its part of the flash (TL322X: properties/chip.yaml
 * n22 rom, the rom address of its cpu/N22/properties/chip.yaml).
 *
 * The startup file of the main core calls it after the pre-init, before main(): the drivers and
 * the servers the core calls (e.g. TLK_GPIO_SERVER) are set up. Called again, it restarts the
 * core: held in reset, its mailbox queues set up empty, started from its image again.
 *
 * Only in the image of the main core (TL322X: the D25), with CONFIG_TLK_MULTICORE_USE_SLAVE_CORES.
 *
 * @return None.
 */
void tlk_multicore_start(void);

#endif
