#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "un_minimal.h"
uint8_t UCSR0B,UCSR0A,UBRR0H,UBRR0L,UCSR0C,PORTD,DDRD,SREG;
static uint16_t tick;
static uint8_t pin=1,low,rx[32],rh,rt,tx[1024],quota;
static uint8_t inject_before,inject_after;
void un_put(uint8_t b);
static unsigned tn;
static unsigned finish_replies, name_replies, cancel_replies;
static unsigned score_replies;
static uint8_t finish_error;
static uint8_t closing,closed;static uint16_t close_at;
static uint8_t staging,staged[54],staged_n;
uint8_t frog_replaying;
volatile uint8_t render_lines_count=200;
static int sprites_visible=1;
static uint32_t state, history[8];
void FrogSave(uint16_t f){history[f&7]=state;}
void FrogRestore(uint16_t f){state=history[f&7];}
uint32_t FrogNetworkHash(uint16_t f){return history[f&7];}
void SetSpriteVisibility(int visible){sprites_visible=visible;}
static UnRx endpoint;
uint16_t GetVsyncCounter(void){return tick;}
void WaitVsync(int n){
    if((DDRD&8u) && !(PORTD&8u))assert(!low); /* reset must release GPIO0 */
    tick+=n;quota=255;
}
void um_drive(uint8_t value){
    low=value;
    if(value){uint8_t n=inject_after;inject_after=0;while(n--)un_put(0);}
}
uint8_t um_pin(void){return pin;}
void InitUartRxBuffer(void){rh=rt=0;}
void InitUartTxBuffer(void){tn=0;}
uint8_t UartUnreadCount(void){
    uint8_t count=(rh-rt)&31,n=inject_before;inject_before=0;
    while(n--)un_put(0); /* ISR after the foreground's empty-ring snapshot. */
    return count;
}
int16_t UartReadChar(void){if(rh==rt)return -1;uint8_t b=rx[rt];rt=(rt+1)&31;return b;}
int8_t UartSendChar(uint8_t b){
    if(!quota)return -1;
    quota--;assert(tn<sizeof tx);tx[tn++]=b;
    if(un_receive(&endpoint,b)){
        if(endpoint.data[0]==UN_CANCEL){
            cancel_replies++;
            if(!closing && !closed){closing=1;close_at=tick;}
            uint8_t result=closed || (uint16_t)(tick-close_at)>=2;
            if(result){closed=1;closing=0;}
            un_send(UN_CANCEL_REPLY,&result,1);
        }else if(endpoint.data[0]==UM_REQUEST){
            uint8_t op=endpoint.data[2];
            if(op==UM_START)closed=closing=0;
            if(score_replies){
                assert(op==UM_BARRIER && endpoint.data[3]==2);
                uint8_t response[2]={endpoint.data[1],UM_OK};
                un_send(UM_REPLY,response,2);score_replies++;
            }else if(name_replies){
                assert(op==UM_DISPLAY_NAME && endpoint.data[4]==16);
                uint8_t response[20]={endpoint.data[1],UM_OK,endpoint.data[3],16};
                if(name_replies==1){response[1]=0;un_send(UM_REPLY,response,2);}
                else{memcpy(response+4,"abcdefghijklmnop",16);un_send(UM_REPLY,response,20);}
                name_replies++;
            }else if(finish_replies){
                uint8_t response[13]={endpoint.data[1],UM_OK};
                if(op==UM_CHECK){assert(finish_replies==1);un_send(UM_REPLY,response,2);}
                else if(op==UM_CHECK_STATUS){
                    assert(finish_replies==2);
                    if(finish_error){response[1]=UM_ERROR;response[2]=finish_error;un_send(UM_REPLY,response,3);}
                    else{response[2]=1;response[11]=3;un_send(UM_REPLY,response,13);}
                }
                else{assert(op==UM_END && finish_replies==3);un_send(UM_REPLY,response,2);}
                finish_replies++;
            }
        }
    }
    return 0;
}
void un_put(uint8_t b){
    if(staging){assert(staged_n<sizeof staged);staged[staged_n++]=b;return;}
    uint8_t next=(rh+1)&31;assert(next!=rt);rx[rh]=b;rh=next;low=0;
}
#include "uzenet_pipe.c"
static void pump(void){quota=7;UzeNet_Pump();}
static void drain(void){for(int i=0;i<20 && net.serial.length;i++)pump();assert(!net.serial.length);}
static void reply(uint8_t status,const uint8_t *body,uint8_t n){
    uint8_t p[24]={net.serial.tag,status};
    if(n)memcpy(p+2,body,n);
    staged_n=0;staging=1;un_send(UM_REPLY,p,n+2);staging=0;
    for(unsigned at=0;at<staged_n;){
        unsigned stop=at+13;if(stop>staged_n)stop=staged_n;
        while(at<stop)un_put(staged[at++]);
        pump();
    }
}
static void start(uint8_t slot){
    static uint8_t setup[25];
    uint8_t warm=um_session_reusable;
    pin=1;tick=0;UzeNet_Start(setup);assert(net.phase==NET_ENTER && !low);
    if(warm){assert(net.serial.phase==UM_READY);pump();drain();}
    else{
    tick=6;pump();assert(low);
    tick=8;pump();assert(!low);
    pin=0;pump();pin=1;pump();assert(net.serial.phase==UM_ENTRY && low);
    uint8_t entered[]={'U','N',4,2,0xe5,0,0,13,12,40};
    un_send(0x80,entered,sizeof entered);pump();pump();drain();
    }
    UnRx decoded={0};unsigned count=0;
    for(unsigned i=0;i<tn;i++)if(un_receive(&decoded,tx[i]))count++;
    assert(count==1 && decoded.data[0]==UM_REQUEST && decoded.data[2]==UM_START);
    assert(!memcmp(decoded.data+3,"FRGFEAST",8));
    assert(decoded.data[19]==1 && decoded.data[20]==2 && decoded.data[21]==0xc2);
    assert(decoded.data[22]==2 && decoded.data[23]==4);
    uint8_t room[]={1u<<slot,3,2,0x12,0x34,0x56,0x78};
    reply(UM_OK,room,sizeof room);
    assert(UzeNet_MatchStarted() && UzeNet_GetLocalSlot()==slot);
    assert(UzeNet_GetSeed()==(0x3412^0x7856));
    UzeNet_BeginRound();drain();assert(net.phase==NET_BARRIER);
    reply(UM_OK,0,0);assert(net.phase==NET_NEXT);
}

static void complete(void){
    UzeNet_CompleteFrame();drain();
    if(net.phase==NET_CHECK){
        assert(net.request[2]==UM_CHECK && net.request[5]==0 && net.request[6]==0);
        reply(0,0,0);assert(net.phase==NET_RECHECK);pump();drain();
        reply(UM_OK,0,0);
    }
}
static unsigned effects(uint16_t word){
    /* Every input predicate used by the online simulation and round menu.
     * Preserving these for old AND new words also preserves button edges. */
    const uint16_t masks[]={BTN_UP|BTN_A|BTN_Y, BTN_B|BTN_X|BTN_SL|BTN_SR,
        BTN_A|BTN_B|BTN_X|BTN_Y, BTN_LEFT, BTN_RIGHT, BTN_DOWN,
        BTN_UP, BTN_A, BTN_START};
    unsigned result=0;
    for(unsigned i=0;i<sizeof masks/sizeof masks[0];i++)result|=!!(word&masks[i])<<i;
    return result|(((word&(BTN_START|BTN_SELECT))==(BTN_START|BTN_SELECT))<<9);
}
static uint16_t normalize(uint16_t input){
    memset(&net,0,sizeof net);rh=rt=0;quota=0;
    net.phase=NET_NEXT;net.serial.phase=UM_READY;
    UzeNet_QueueInput(input);
    assert(net.request[2]==UM_EXCHANGE);
    return net.request[3]|((uint16_t)net.request[4]<<8);
}
int main(void){
    unsigned reduced=0;
    for(unsigned input=0;input<65536;input++){
        uint16_t canonical=normalize(input);
        assert(effects(input)==effects(canonical));
        assert(normalize(canonical)==canonical);
        reduced+=canonical!=input;
    }
    assert(reduced==53248);
    printf("Canonical controls: all 65536 words preserve gameplay/menu predicates; %u aliases removed\n",reduced);
    memset(&net,0,sizeof net);rh=rt=0;quota=255;

    /* Every possible old/new in-flight burst around an interrupted resume.
     * Each burst is bounded by 13 ESP tail bytes plus 2 hardware bytes. */
    for(uint8_t before=0;before<=15;before++)for(uint8_t after=0;after<=15;after++){
        memset(&net,0,sizeof net);rh=rt=0;tick=0;
        net.phase=NET_CONNECT;net.serial.phase=UM_READY;net.serial.reserve=15;
        inject_before=before;inject_after=after;pump();
        assert(UartUnreadCount()==before+after && before+after<=30);
        pump();assert(!UartUnreadCount() && low);
    }
    for(uint8_t slot=0;slot<2;slot++){
        start(slot);state=0;FrogSave(0);
        for(unsigned frame=0;frame<520;frame++){
            tn=0;UzeNet_QueueInput(0x7e7d);drain();
            if(frame==2){
                uint8_t saved[12];memcpy(saved,net.request,12);
                tick+=16;pump();drain();assert(!memcmp(saved,net.request,12));
            }
            uint16_t a,b;
            if(frame && !(frame%13)){
                uint8_t first=(uint8_t)(frame-4), repair[]={first,4};
                reply(UM_REPAIR|UM_OOB,repair,2);
                assert(UzeNet_HasRepair());
                assert(!UzeNet_ExchangeInputs(0,&a,&b));drain();
                assert(frog_replaying && render_lines_count==(FF_ROLLBACK_BLANK?0:200) && net.request[2]==UM_BURST);
                assert(!sprites_visible);
                uint32_t expected=history[(frame-4)&7];
                uint8_t burst[18]={first,4};
                for(uint8_t j=0;j<4;j++){burst[2+j*4]=0x7e;burst[3+j*4]=j;burst[4+j*4]=0x7d;burst[5+j*4]=j;}
                reply(UM_OK,burst,sizeof burst);
                for(uint8_t j=0;j<4;j++){
                    assert(UzeNet_ExchangeInputs(0,&a,&b));
                    assert(a==((uint16_t)j<<8|0x7e) && b==((uint16_t)j<<8|0x7d));
                    state=state*33+a+b;expected=expected*33+a+b;
                    complete();assert(net.frame==frame);
                    if(j<3)assert(net.phase==NET_REPLAY_RUN);
                    else assert(net.request[2]==UM_BURST_ACK && net.request[3]==(uint8_t)frame);
                }
                reply(UM_OK,0,0);assert(!frog_replaying && !UzeNet_HasRepair() && state==expected);
                UzeNet_QueueInput(0);drain();
            }
            uint8_t pads[]={frame,frame>>8,~frame,(~frame)>>8};
            reply(UM_OK|UM_OOB,pads,4);
            assert(UzeNet_ExchangeInputs(0,&a,&b));
            assert(a==frame && b==(uint16_t)~frame);
            assert(!UzeNet_ExchangeInputs(0,&a,&b));
            state=state*33+a+b;complete();assert(net.frame==frame+1);
        }
        UzeNet_Stop();
    }
    start(0);net.frame=20;
    assert(!UzeNet_ScoreReady());drain();
    assert(net.phase==NET_SETTLE && net.request[2]==UM_SETTLE);
    uint8_t score_repair[]={19,1};reply(UM_REPAIR,score_repair,2);
    assert(net.phase==NET_REPAIR && !UzeNet_ScoreReady());
    /* A completed replay returns to NEXT and requests a fresh drain. */
    net.phase=NET_NEXT;assert(!UzeNet_ScoreReady());drain();reply(UM_OK,0,0);
    assert(UzeNet_ScoreReady());
    UzeNet_QueueInput(0xffff);assert(Idle() && net.phase==NET_ROOM);
    tick+=2000;pump();assert(UzeNet_ScoreReady()); /* 34 seconds in name entry */
    score_replies=1;quota=255;UzeNet_ResumeRound();
    assert(score_replies==2 && net.phase==NET_NEXT && Idle());
    score_replies=0;UzeNet_Stop();
    start(0);net.phase=NET_ROOM;name_replies=1;quota=255;
    char name[17];assert(UzeNet_ReadName(1,name)==16);
    assert(!strcmp(name,"ABCDEFGHIJKLMNOP") && name_replies==3 && net.phase==NET_ROOM);
    name_replies=0;UzeNet_Stop();
    start(0);net.frame=6;net.request[2]=UM_CHECK_STATUS;Request(NET_STATUS,0);drain();
    assert(um_retry(&net.serial));
    uint8_t status[13]={net.serial.tag,UM_OK,1,0,0,0,0,0,0,0,0,3,0};
    un_send(UM_REPLY,status,13);quota=0;UzeNet_Pump();
    assert(net.phase==NET_NEXT && net.serial.length && net.request[2]==UM_CHECK_STATUS);
    drain();assert(Idle());UzeNet_Stop();
    start(0);UzeNet_QueueInput(0);drain();
    uint8_t bad[]={0,5};reply(UM_REPAIR,bad,2);assert(UzeNet_HasError());
    UzeNet_Stop();start(0);UzeNet_QueueInput(0);drain();tick+=900;pump();assert(UzeNet_HasError());
    UzeNet_Stop();start(0);net.frame=6;finish_replies=1;quota=255;UzeNet_EndRound();
    assert(finish_replies==4 && net.phase==NET_DONE && !low);
    for(uint8_t error=3;error<=9;error+=6){
        finish_replies=0;UzeNet_Stop();start(0);net.frame=6;
        finish_error=error;finish_replies=1;quota=255;UzeNet_EndRound();
        assert(finish_replies==3 && net.phase==NET_DONE && !UzeNet_HasError());
    }
    assert(cancel_replies>4);
    puts("PASS: FrogFeast soft leave/rejoin through BUSY and CLOSE fence, GPIO0 released for fallback reset");
    puts("Rollback UART: PASS (1040 grants, 312 replay steps, suffix/tag wrap, retries, checks, terminal agreement)");
    return 0;
}
