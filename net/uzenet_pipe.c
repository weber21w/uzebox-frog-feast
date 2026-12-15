#include "uzenet_pipe.h"
#if WITH_UZENET
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <string.h>
#include <uzebox.h>
#include "un_minimal.h"
#include "un_cancel.h"
#include "network_compat.h"

void InitUartRxBuffer(void);
void InitUartTxBuffer(void);
uint8_t UartUnreadCount(void);
int8_t UartSendChar(uint8_t data);
int16_t UartReadChar(void);

enum { NET_OFF, NET_ENTER, NET_CONNECT, NET_ROOM, NET_BARRIER,
       NET_NEXT, NET_WAIT, NET_RUN, NET_STEP, NET_CHECK, NET_RECHECK,
       NET_END, NET_DONE, NET_FAILED, NET_FINISH, NET_REPAIR, NET_REPLAY_WAIT, NET_REPLAY_RUN, NET_REPLAY_STEP, NET_STATUS, NET_NAME, NET_SETTLE };
typedef struct {
    UnMinimal serial;
    uint8_t request[12];
    uint16_t seed, since;
    uint8_t phase, slot, count, error;
    uint16_t frame;
} FrogNetwork;
static FrogNetwork net;
#ifdef __AVR__
typedef char network_size_check[sizeof(FrogNetwork)<=64?1:-1];
#endif
#ifndef FF_INPUT_DELAY
#define FF_INPUT_DELAY 2
#endif
#if FF_INPUT_DELAY < 1 || FF_INPUT_DELAY > 2
#error FF_INPUT_DELAY must be one or two frames
#endif
extern uint8_t frog_replaying;
extern void FrogSave(uint16_t frame);
extern void FrogRestore(uint16_t frame);
extern uint32_t FrogNetworkHash(uint16_t frame);
extern volatile uint8_t render_lines_count;
#ifndef FF_ROLLBACK_BLANK
#define FF_ROLLBACK_BLANK 0
#endif
static const uint8_t config[25] PROGMEM = {
    0,0,UM_START,'F','R','G','F','E','A','S','T',
    FF_NET_COMPAT_BYTES,0,0,0,0,1,2,0xc2,FF_INPUT_DELAY,4,0
};

/* The stock 32/8-byte kernel rings are the only UART buffers. The generated
 * mixer releases PA7 on EVERY RX byte in place of a two-cycle delay. Only
 * foreground resumes it, with room for the complete ESP tail plus two bytes
 * in the AVR UART. This keeps Mode 3 + five-channel audio at 28 UART cycles. */
uint8_t um_write(uint8_t byte){return UartSendChar(byte)==0;}
static void Release(void){
#ifdef __AVR__
    __asm__ __volatile__("cbi %0,7\n\tcbi %1,7" ::
        "I" (_SFR_IO_ADDR(DDRA)), "I" (_SFR_IO_ADDR(PORTA)) : "memory");
#else
    um_drive(0);
#endif
}
/* Share the clock conversion across request/start/pump instead of inlining
 * three copies into the nearly full application ROM. */
static __attribute__((noinline)) uint16_t Now(void){return GetVsyncCounter()*17u;}
static bool Idle(void){return !(net.serial.pending | net.serial.length);}
static bool Request(uint8_t phase,uint8_t size){
    if(!um_request(&net.serial,net.request,size))return false;
    net.phase=phase;net.since=Now();return true;
}
void UzeNet_Init(void){UCSR0B=0;Release();}
void UzeNet_ForceError(void){um_flow(&net.serial,0);net.phase=NET_FAILED;}
void UzeNet_Start(uint8_t setup[25]){
    UzeNet_Init();memset(&net,0,sizeof net);
    InitUartRxBuffer();InitUartTxBuffer();
    UCSR0A=_BV(U2X0);UBRR0H=0;UBRR0L=30;
    UCSR0C=_BV(UCSZ01)|_BV(UCSZ00);
    memcpy_P(setup,config,sizeof config);
    um_reconnect(&net.serial,Now(),13,2);
    net.serial.tx=setup;net.phase=NET_ENTER;
}
void UzeNet_Stop(void){
    uint8_t cancelled=UM_CANCEL_KERNEL(&net.serial,31u);
    UCSR0B=0;
    frog_replaying=0;
    net.phase=NET_OFF;
    if(!cancelled){
        um_abort(&net.serial); /* Release GPIO0 before resetting the ESP. */
        PORTD&=(uint8_t)~_BV(PD3);DDRD|=_BV(PD3);
        WaitVsync(2);DDRD&=(uint8_t)~_BV(PD3);
    }
    InitUartRxBuffer();InitUartTxBuffer();
}
bool UzeNet_HasError(void){return net.phase==NET_FAILED;}
bool UzeNet_HasRepair(void){return net.phase==NET_REPAIR || frog_replaying;}
bool __attribute__((noinline)) UzeNet_MatchStarted(void){return net.phase==NET_ROOM && Idle();}
uint8_t UzeNet_GetLocalSlot(void){return net.slot;}
uint16_t UzeNet_GetSeed(void){return net.seed;}
uint8_t UzeNet_GetError(void){return net.error;}
UzeNetPhase UzeNet_GetPhase(void){
    if(net.phase==NET_OFF || net.phase==NET_DONE)return UZENET_PHASE_OFF;
    if(net.phase==NET_FAILED)return UZENET_PHASE_ERROR;
    if(net.phase==NET_ENTER)return UZENET_PHASE_CONNECTING;
    if(net.phase==NET_CONNECT)return UZENET_PHASE_WAITING_PLAYER;
    return UZENET_PHASE_MATCH;
}

void UzeNet_Pump(void){
    if(net.phase==NET_OFF || net.phase==NET_DONE || net.phase==NET_FAILED)return;
    uint16_t now=Now();um_poll(&net.serial,now,7);
    if(net.serial.phase==UM_FAULT){UzeNet_ForceError();return;}
    if(net.serial.phase>=UM_ENTRY && net.serial.phase<=UM_READY &&
       UCSR0B!=(_BV(RXEN0)|_BV(TXEN0)))
        UCSR0B=_BV(RXEN0)|_BV(TXEN0);
    if(net.serial.phase==UM_READY){
        if(net.phase==NET_ENTER){
            if(um_request(&net.serial,net.serial.tx,21)){
                net.phase=NET_CONNECT;net.since=now;
            }
        }else if(net.phase==NET_RECHECK && Idle()){
            uint16_t since=net.since;
            Request(NET_CHECK,8);net.since=since;
        }
        if(!net.serial.pending)net.serial.since=now;
        else if((uint16_t)(now-net.serial.since)>=250 && um_retry(&net.serial))
            net.serial.since=now;
    }
    uint8_t budget=32;
    /* Retain the validated ROOM/RUN record until the game has consumed it. */
    while((net.phase==NET_ENTER || net.phase==NET_CONNECT ||
           net.phase==NET_WAIT || net.phase==NET_BARRIER ||
           net.phase==NET_CHECK || net.phase==NET_END || net.phase==NET_FINISH ||
           net.phase==NET_REPLAY_WAIT || net.phase>=NET_STATUS) && budget--){
        int16_t byte=UartReadChar();if(byte<0)break;
        uint8_t n=um_byte(&net.serial,(uint8_t)byte);if(!n)continue;
        uint8_t *v=net.serial.rx.data;
        if(v[0]!=UM_REPLY)continue;
        if((net.phase==NET_WAIT || net.phase==NET_SETTLE) && (v[2]&~UM_OOB)==UM_REPAIR && n==5){
            uint8_t distance=(uint8_t)(net.frame-v[3]);
            if(!distance || distance>4 || distance!=v[4]){UzeNet_ForceError();break;}
            net.count=distance;net.phase=NET_REPAIR;continue;
        }
        if((v[2] & (uint8_t)~UM_OOB)!=UM_OK){
            if(!v[2] && n==3 && net.phase==NET_NAME){net.count=0;net.phase=NET_ROOM;continue;}
            if(!(v[2]&~UM_OOB) && n==3 && net.phase==NET_CHECK){
                net.phase=NET_RECHECK;continue;
            }
            /* The other console can finish END before our END reply. */
            if((net.phase==NET_END || net.phase==NET_STATUS) && n==4 &&
               (v[2] & (uint8_t)~UM_OOB)==UM_ERROR && (v[3]==9 || v[3]==3)){
                net.phase=NET_DONE;continue;
            }
            net.error=n==4?v[3]:1;UzeNet_ForceError();break;
        }
        if(net.phase==NET_CONNECT && n==10 && (v[3]==1 || v[3]==2) &&
           v[4]==3 && v[5]==2){
            net.slot=v[3]-1;
            net.seed=((uint16_t)v[6]|((uint16_t)v[7]<<8)) ^
                     ((uint16_t)v[8]|((uint16_t)v[9]<<8));
            if(!net.seed)net.seed=0xace1;
            net.phase=NET_ROOM;
        }else if(net.phase==NET_NAME && n>=5 && v[3]==net.request[3] && v[4]<=16 && n==5+v[4]){
            net.count=v[4];net.phase=NET_ROOM;
        }else if(net.phase==NET_SETTLE && n==3)net.phase=NET_ROOM;
        else if(net.phase==NET_WAIT && n==7)net.phase=NET_RUN;
        else if(net.phase==NET_REPLAY_WAIT && net.count && n==5+4*net.count &&
                v[3]==(uint8_t)(net.frame-net.count) && v[4]==net.count)net.phase=NET_REPLAY_RUN;
        else if(net.phase==NET_REPLAY_WAIT && n==3 && !net.count){
#ifdef __AVR__
            __asm__ __volatile__(".global frog_replay_done\nfrog_replay_done:" ::: "memory");
#endif
            frog_replaying=0;net.phase=NET_NEXT;
        }else if(net.phase==NET_STATUS && n==14){
            if(v[3]&2){net.error=6;UzeNet_ForceError();}
            else if((v[3]&1) && v[12]==3 && !v[13] &&
                    v[4]==(uint8_t)(net.frame-6) && v[5]==(uint8_t)((net.frame-6)>>8) && !v[6] && !v[7])net.phase=NET_NEXT;
            else net.phase=NET_FINISH;
        }
        else if((net.phase==NET_BARRIER || net.phase==NET_CHECK || net.phase==NET_FINISH) && n==3)
            net.phase=NET_NEXT;
        else if(net.phase==NET_END && n==3)net.phase=NET_DONE;
        else{net.error=1;UzeNet_ForceError();}
    }
    if(net.serial.phase==UM_FAULT){UzeNet_ForceError();return;}
    /* Never mask HSYNC around flow-control calls. Resume only from an empty
     * ring: if an ISR intervenes after the count, its PA7 release permits at
     * most 13 tail + 2 hardware bytes. Reasserting readiness then permits at
     * most another 15, still within the 31 usable slots. The RX ISR releases
     * PA7 on every byte; foreground drains the ring before resuming again. */
    net.serial.ready=0;
    if(net.phase==NET_DONE)Release();
    else um_flow(&net.serial,UartUnreadCount()?0:31);
    /* Matchmaking may wait indefinitely; a stalled live game may not. */
    if((net.phase==NET_WAIT || net.phase==NET_CHECK || net.phase==NET_RECHECK ||
        net.phase==NET_BARRIER || net.phase==NET_END || net.phase==NET_REPLAY_WAIT || net.phase>=NET_STATUS) &&
       (uint16_t)(now-net.since)>=15000u)UzeNet_ForceError();
}
void UzeNet_Update(void){UzeNet_Pump();}
uint8_t UzeNet_ReadName(uint8_t seat,char *name){
    net.count=0;
    for(uint8_t tries=0;tries<60 && !UzeNet_HasError();tries++){
        if(!UzeNet_MatchStarted())break;
        net.request[2]=UM_DISPLAY_NAME;net.request[3]=seat;net.request[4]=16;
        Request(NET_NAME,2);
        while((net.phase==NET_NAME || !Idle()) && !UzeNet_HasError())UzeNet_Pump();
        if(net.count)break;
        Release();WaitVsync(1);
    }
    uint8_t n=net.count;
    for(uint8_t i=0;i<n;i++){
        uint8_t c=net.serial.rx.data[5+i];
        if(c>='a' && c<='z')c-='a'-'A';
        name[i]=c;
    }
    name[n]=0;return n;
}
void UzeNet_BeginRound(void){
    if(!UzeNet_MatchStarted()){UzeNet_ForceError();return;}
    net.frame=0;frog_replaying=0;FrogSave(0);
    net.request[2]=UM_BARRIER;net.request[3]=1;Request(NET_BARRIER,1);
}
/* Drain predictions before borrowing game storage for local score/name entry.
 * A SETTLE repair follows the ordinary replay path, then retries this gate.
 * NET_ROOM parks QueueInput while presentation runs independently on each AVR. */
bool UzeNet_ScoreReady(void){
    if(net.phase==NET_NEXT && Idle()){
        net.request[2]=UM_SETTLE;Request(NET_SETTLE,0);
    }
    return UzeNet_MatchStarted();
}
void UzeNet_ResumeRound(void){
    net.request[2]=UM_BARRIER;net.request[3]=2;Request(NET_BARRIER,1);
    while((net.phase!=NET_NEXT || !Idle()) && !UzeNet_HasError()){
        /* Name entry has no time limit; keep the ready peer waiting too. */
        net.since=Now();UzeNet_Pump();
    }
}
void UzeNet_QueueInput(uint16_t input){
    if(net.phase==NET_NEXT && Idle()){
        /* X/B and R/L have identical effects in every network game/menu
         * state. Select alone does nothing; preserve the complete quit chord.
         * Canonicalize before prediction, not against delayed local state. */
        if(input&BTN_X)input=(input&~BTN_X)|BTN_B;
        if(input&BTN_SR)input=(input&~BTN_SR)|BTN_SL;
        if(!(input&BTN_START))input&=~BTN_SELECT;
        net.request[2]=UM_EXCHANGE;
        net.request[3]=(uint8_t)input;net.request[4]=input>>8;
        Request(NET_WAIT,2);UzeNet_Pump();
    }
}
bool UzeNet_ExchangeInputs(uint16_t input,uint16_t *p0,uint16_t *p1){
    UzeNet_Pump();
    if(net.phase==NET_REPAIR && Idle()){
        frog_replaying=1;
        /* Skip sprite compositing during repair, retaining background video.
         * Full scanline blanking remains an explicit profiling option only. */
        SetSpriteVisibility(false);
        if(FF_ROLLBACK_BLANK)render_lines_count=0;
        FrogRestore(net.frame-net.count);
        net.request[2]=UM_BURST;net.request[3]=UM_BURST_REPLAY;
        net.request[4]=net.count;net.request[5]=16;Request(NET_REPLAY_WAIT,3);
    }
    if(!frog_replaying)UzeNet_QueueInput(input);
    if((net.phase!=NET_RUN && net.phase!=NET_REPLAY_RUN) || !Idle())return false;
    uint8_t *v=net.serial.rx.data+3;
    if(frog_replaying)v+=2+4*(net.serial.rx.data[4]-net.count);
    *p0=(uint16_t)v[0]|((uint16_t)v[1]<<8);
    *p1=(uint16_t)v[2]|((uint16_t)v[3]<<8);
    net.phase=frog_replaying?NET_REPLAY_STEP:NET_STEP;return true;
}
static void Check(uint16_t frame){
    uint32_t index=frame;
    uint32_t hash=FrogNetworkHash(frame+1);
    net.request[2]=UM_CHECK;
    memcpy(net.request+3,&index,4);memcpy(net.request+7,&hash,4);
    Request(NET_CHECK,8);
}
static __attribute__((noinline)) void WaitIdle(void){
    while((!Idle() || net.phase==NET_RECHECK) && !UzeNet_HasError())UzeNet_Pump();
}
void UzeNet_CompleteFrame(void){
    if(net.phase==NET_REPLAY_STEP){
        FrogSave(net.frame- --net.count);
        if(net.count)net.phase=NET_REPLAY_RUN;
        else{net.request[2]=UM_BURST_ACK;net.request[3]=(uint8_t)net.frame;Request(NET_REPLAY_WAIT,1);}
    }else if(net.phase==NET_STEP){
        FrogSave(++net.frame);
        /* At RUN f, window=4 guarantees f-4 is already released. Hash the
         * saved state AFTER f-5, never speculative current state. */
        if(net.frame>=6 && (net.frame&63)==6)Check(net.frame-6);
        else net.phase=NET_NEXT;
    }
}
void UzeNet_EndRound(void){
    uint16_t start=Now();
    WaitIdle();
    if(UzeNet_HasError())return;
    /* Game logic freezes on the terminal frame, then simulates five more
     * grants to move it outside the prediction window. Both peers submit
     * that same confirmed checkpoint and wait for both hashes before END.
     * A barrier cannot be used here: newer frozen grants may be predicted. */
    Check(net.frame-6);
    WaitIdle();
    if(UzeNet_HasError())return;
    net.phase=NET_FINISH;
    /* Retain STATUS through an in-flight retry even if its reply arrived. */
    while((net.phase!=NET_NEXT || !Idle()) && net.phase!=NET_DONE && !UzeNet_HasError()){
        if(net.phase==NET_FINISH && Idle()){
            net.request[2]=UM_CHECK_STATUS;Request(NET_STATUS,0);
        }
        UzeNet_Pump();
        if((uint16_t)(Now()-start)>=15000u)UzeNet_ForceError();
    }
    if(net.phase==NET_DONE || UzeNet_HasError())return;
    net.request[2]=UM_END;Request(NET_END,0);
    while(net.phase!=NET_DONE && !UzeNet_HasError())UzeNet_Pump();
}
#endif
