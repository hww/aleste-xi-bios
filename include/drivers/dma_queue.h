#ifndef DRIVERS_DMA_QUEUE_H
#define DRIVERS_DMA_QUEUE_H

#include <stdint.h>
#include "drivers/dma.h"

uint8_t dmaq_detect(void);
void    dmaq_install(void);
void    dmaq_uninstall(void);
uint8_t dmaq_submit(const dma_req_t *req);
void    dmaq_wait(uint8_t ticket);

#endif /* DRIVERS_DMA_QUEUE_H */
