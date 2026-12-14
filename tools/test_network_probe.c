#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define UR_PACKET_MAX 128
static struct {uint8_t endpoint[6];} un_client;
static unsigned relay,peer;
static int uc_receive(void *c,const uint8_t *p,unsigned n,uint32_t now){(void)c;(void)p;(void)n;(void)now;relay++;return 1;}
static int ud_receive(void *c,const uint8_t *p,unsigned n,const uint8_t *a,uint32_t now){(void)c;(void)p;(void)n;(void)a;(void)now;peer++;return 1;}
#include "network_probe.inc"
int main(void){
 setenv("FROG_DELAY_MS","20",1);setenv("FROG_JITTER_MS","5",1);
 setenv("FROG_NETWORK_SEED","12345",1);
 uint8_t packet[48]={0},a[6]={0};
 for(unsigned i=0;i<100;i++){a[0]=i&1;probe_receive(packet,48,a,0);}
 probe_release(14);assert(probe_delivered==0 && probe_used==100);
 probe_release(25);assert(probe_delivered==100 && !probe_used && relay==50 && peer==50);
 probe_loss=1000;
 for(unsigned i=0;i<100;i++)probe_receive(packet,48,a,30);
 assert(probe_dropped==100 && !probe_used);
 probe_loss=probe_delay=probe_jitter=0;probe_receive(packet,48,a,40);
 assert(probe_delivered==101 && !probe_used);
 probe_delay=20;
 /* Deadline arithmetic must remain correct across the millisecond wrap. */
 probe_receive(packet,48,a,UINT32_MAX-10);probe_release(8);assert(probe_used==1);
 probe_release(9);assert(!probe_used);
 puts("UDP probe: PASS (relay/peer, delay/jitter bounds, 100% loss, zero delay, clock wrap)");
}
