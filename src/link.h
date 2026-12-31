/* The Saturn link cable (HSS-0107): the serial port of the first SH-2, 8 data bits, no parity, 1 stop bit, one interrupt for every byte.
   After an earlier link driver for another Saturn port. Different here: it lives beside the port's own interrupts (blanking and watchdog),
   so it touches neither the SCU mask nor the vector base; packets have any length up to LINK_MAX; the speed is chosen when it opens. */
#ifndef LINK_H
#define LINK_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
#define LINK_MAX 224
#define LINK_ROOM 512                    /* bytes received and not yet read; a power of two */
typedef struct { volatile u32 sent, came; volatile u16 over, frame, parity, longest; u32 good, wrong, skipped; } linkstat_t;
extern linkstat_t link_stat;              /* longest: longest gap between two sending interrupts, in timer steps */
void link_vectors(u32 *table);            /* put the three port interrupts in the vector table the program already uses */
void link_open(int speed, int len);       /* speed 0-7: 209,900 / (speed + 1) bits a second; len: whole packet with its 5 bytes of wrapping */
void link_close(void);
int link_send(const u8 *body);            /* len - 5 bytes. 0: the last packet is still on its way */
int link_poll(u8 *body);                  /* 1: the newest whole packet that came */
void link_last(u8 *to, int n);            /* last n bytes that came, for a test screen */
int link_idle(void);                      /* everything has left the port */
#endif
