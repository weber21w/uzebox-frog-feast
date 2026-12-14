#ifndef FROGFEAST_UZENET_PIPE_H
#define FROGFEAST_UZENET_PIPE_H

#include <stdbool.h>
#include <stdint.h>

#ifndef WITH_UZENET
#define WITH_UZENET 0
#endif

typedef enum {
	UZENET_PHASE_OFF = 0,
	UZENET_PHASE_CONNECTING,
	UZENET_PHASE_WAITING_PLAYER,
	UZENET_PHASE_MATCH,
	UZENET_PHASE_ERROR
} UzeNetPhase;

#if WITH_UZENET

void UzeNet_Init(void);
/* Borrow setup until MatchStarted; it must not be modified in the lobby. */
void UzeNet_Start(uint8_t setup[25]);
void UzeNet_Stop(void);
void UzeNet_Update(void);
void UzeNet_Pump(void);
void UzeNet_ForceError(void);
static inline bool UzeNet_CanCancel(void){return true;}
bool UzeNet_HasError(void);
bool UzeNet_HasRepair(void);
bool UzeNet_MatchStarted(void);
UzeNetPhase UzeNet_GetPhase(void);
uint8_t UzeNet_GetLocalSlot(void);
uint16_t UzeNet_GetSeed(void);
uint8_t UzeNet_GetError(void);
void UzeNet_BeginRound(void);
bool UzeNet_ScoreReady(void);
void UzeNet_ResumeRound(void);
uint8_t UzeNet_ReadName(uint8_t seat, char *name);
void UzeNet_CompleteFrame(void);
void UzeNet_EndRound(void);
void UzeNet_QueueInput(uint16_t input);
bool UzeNet_ExchangeInputs(uint16_t rawLocalInput,
		uint16_t *player0Input, uint16_t *player1Input);

#else

#define UzeNet_Init() do{}while(0)
#define UzeNet_Start(setup) do{}while(0)
#define UzeNet_Stop() do{}while(0)
#define UzeNet_Update() do{}while(0)
#define UzeNet_Pump() do{}while(0)
#define UzeNet_ForceError() do{}while(0)
#define UzeNet_CanCancel() true
#define UzeNet_HasError() false
#define UzeNet_MatchStarted() false
#define UzeNet_GetPhase() UZENET_PHASE_OFF
#define UzeNet_GetLocalSlot() 0u
#define UzeNet_GetSeed() 0xace1u
#define UzeNet_GetError() 0u
#define UzeNet_BeginRound() do{}while(0)
#define UzeNet_CompleteFrame() do{}while(0)
#define UzeNet_EndRound() do{}while(0)
#define UzeNet_QueueInput(input) do{}while(0)
#define UzeNet_ExchangeInputs(rawLocalInput, player0Input, player1Input) false

#endif

#endif
