#include "un_minimal.h"
#include <string.h>
void um_abort(UnMinimal *s){s->phase=UM_FAULT;s->ready=0;um_drive(0);}
void um_start(UnMinimal *s,uint16_t now,uint8_t tail,uint8_t hardware){
    s->phase=UM_IDLE;um_drive(0);memset(s,0,sizeof(*s));s->started=s->since=now;
    if(!tail || tail>55 || (unsigned)tail+hardware>253){um_abort(s);return;}
    s->tail=tail;s->reserve=tail+hardware;s->phase=UM_HIGH;
}
/* Shared by producer and foreground. AVR LTO otherwise duplicates this hot
 * routine in both paths, increasing flash without reducing UART work. */
__attribute__((noinline)) void um_flow(UnMinimal *s,uint8_t free){
    if(s->phase<UM_ENTRY || s->phase>UM_READY)return;
    uint8_t ready=free>s->reserve+(s->ready?0:1);
    s->ready=ready;um_drive(ready);
}
uint8_t um_request(UnMinimal *s,uint8_t *p,uint8_t n){
    if(s->phase!=UM_READY || s->pending || s->length || n>22)return 0;
    p[0]=UM_REQUEST;p[1]=++s->tag;uint8_t crc=0;
    for(uint8_t i=0;i<n+3;i++)crc=un_crc8(crc,p[i]);
    p[n+3]=crc;s->tx=p;s->length=n+4;s->pos=0;s->pending=1;return 1;
}
uint8_t um_cancel(UnMinimal *s,uint8_t body[2]){
    if(s->phase!=UM_READY || s->length)return 0;
    body[0]=UN_CANCEL;body[1]=0x1b;s->tx=body;s->length=2;s->pos=0;s->pending=2;return 1;
}
uint8_t um_retry(UnMinimal *s){
    if(s->phase!=UM_READY || !s->pending || s->length)return 0;
    s->length=s->pos-1;s->pos=0;return 1;
}
uint8_t um_snapshot(UnMinimal *s,uint8_t *p,uint8_t n,uint16_t epoch){
    if(s->phase!=UM_READY || s->pending || s->length || (n!=11 && n!=22))return 0;
    p[0]=UN_SNAPSHOT_WRITE;p[1]=epoch;p[2]=epoch>>8;uint8_t crc=0;
    for(uint8_t i=0;i<n+3;i++)crc=un_crc8(crc,p[i]);
    p[n+3]=crc;s->tx=p;s->length=n+4;s->pos=0;return 1;
}
uint8_t um_datagram(UnMinimal *s,uint8_t *p,uint8_t n){
    if(s->phase!=UM_READY || s->pending || s->length || n>24 ||
       (p[0]!=UN_INPUT_WRITE && p[0]!=UN_TIMED_WRITE))return 0;
    uint8_t crc=0;for(uint8_t i=0;i<n+1;i++)crc=un_crc8(crc,p[i]);
    p[n+1]=crc;s->tx=p;s->length=n+2;s->pos=0;return 1;
}
void um_poll(UnMinimal *s,uint16_t now,uint8_t budget){
    if(s->phase>UM_IDLE && s->phase<UM_READY && (uint16_t)(now-s->started)>=2000){um_abort(s);return;}
    switch(s->phase){
    case UM_HIGH:
        if(!um_pin())s->since=now;
        else if((uint16_t)(now-s->since)>=100){s->phase=UM_PULSE;s->since=now;um_drive(1);}
        break;
    case UM_PULSE:
        if((uint16_t)(now-s->since)>90){um_abort(s);return;}
        if((uint16_t)(now-s->since)>=33){s->phase=UM_LOW_ACK;um_drive(0);}break;
    case UM_LOW_ACK:if(!um_pin())s->phase=UM_HIGH_ACK;break;
    case UM_HIGH_ACK:if(um_pin())s->phase=UM_ENTRY;break;
    default:break;
    }
    while(s->phase==UM_READY && s->length && budget--){
        uint8_t pos=s->pos&127,b=(!pos || pos>s->length)?UN_DELIM:s->tx[pos-1];
        uint8_t escape=pos && pos<=s->length && (b==UN_DELIM || b==UN_ESCAPE);
        uint8_t out=(s->pos&128)?b^32:escape?UN_ESCAPE:b;
        if(!um_write(out))break;
        if(escape && !(s->pos&128))s->pos|=128;
        else{ s->pos=pos+1;if(pos>s->length){s->length=0;s->pos=pos;} }
    }
}
uint8_t um_byte(UnMinimal *s,uint8_t b){
    if(s->phase<UM_ENTRY || s->phase>UM_READY)return 0;
    uint8_t n=un_receive(&s->rx,b);if(!n)return 0;
    const uint8_t *p=s->rx.data;
    if(p[0]==0x80){
        if(s->phase!=UM_ENTRY || n!=11 || p[1]!='U' || p[2]!='N' || p[3]!=UN_PROTOCOL_VERSION ||
           p[4]!=2 || (p[5]&0xe5)!=0xe5 || !p[9] || p[9]>54 || p[8]!=p[9]+1 || p[8]>s->tail || p[10]<40)um_abort(s);
        else s->phase=UM_READY;
    }else if(s->phase==UM_READY && s->pending==2 && n==2 && p[0]==UN_CANCEL_REPLY && p[1]<=2){
        if(p[1]==1){s->pending=0;s->tag=0;}return n;
    }else if(s->phase==UM_READY && p[0]==UN_FRAME && n>=5)return n;
    else if(s->phase==UM_READY && p[0]==UN_SNAPSHOT_FRAME &&
            (n==3 || n==4 || n==14 || n==25))return n;
#if UN_MINIMAL_STREAM_EXTENSIONS
    else if(s->phase==UM_READY && p[0]==UN_INPUT_FRAME && (n==3 || n>=11))return n;
    else if(s->phase==UM_READY && p[0]==UN_TIMED_FRAME && (n==3 || n==4 || n==20))return n;
#endif
    else if(s->phase==UM_READY && s->pending==1 && n>=3 && p[0]==UM_REPLY && p[1]==s->tag){
        s->pending=0;return n;
    }
    return 0;
}
