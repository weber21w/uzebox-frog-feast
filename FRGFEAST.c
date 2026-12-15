#include <avr/pgmspace.h>
#include <string.h>
#include <avr/interrupt.h>

#include <defines.h>
#include <uzebox.h>
#include <stdint.h>
//#include <petitfatfs/pff.h>

#include "data/graphics/graphics.inc"
#include "data/sound/patches.inc"
#include "data/sound/music-compressed.inc"

#include "FFDefines.h"
#include "graphics.h"
#include "net/uzenet_pipe.h"
#include "input/frog_input.h"

/* UzeVBP performs its Hyperkin-compatible controller transaction from
 * foreground code, not from a VSync callback.  Route FrogFeast's explicit
 * waits through the same arrangement: sample immediately before sleeping, so
 * the existing post-VSync UpdatePads() sees that sample on the upcoming frame. */
#define WaitVsync FFInput_WaitVsync

#include "rtl.h"
#include "gui.h"
#include "ai.h"

#if WITH_UZENET
#include <spiram.h>
#ifndef FF_ROLLBACK_BLANK
#define FF_ROLLBACK_BLANK 0
#endif
extern volatile uint8_t render_lines_count;
/* Eight slots preserve four previous frames plus the current boundary and
 * the older confirmed checkpoint used by CHECK. No SRAM staging buffer. */
void FrogSave(uint16_t frame){
    SpiRamWriteFrom(0,(frame&7u)*64u,&game,sizeof game);
}
void FrogRestore(uint16_t frame){
    SpiRamReadInto(0,(frame&7u)*64u,&game,sizeof game);
}
uint32_t FrogNetworkHash(uint16_t frame){
    uint32_t hash=2166136261UL;
    SpiRamSeqReadStart(0,(frame&7u)*64u);
    for(uint8_t i=0;i<64;i++){
        uint8_t v=SpiRamSeqReadU8();
        if(i==62)v&=0xe0; /* Local music/sound preferences are not game state. */
        hash=(hash^v)*16777619UL;
    }
    SpiRamSeqReadEnd();
    return hash;
}
static uint8_t FrogSpi(uint8_t v){
    (void)SPSR;(void)SPDR;
    SPDR=v;while(!(SPSR&_BV(SPIF))){}
    return SPDR;
}
static bool FrogRollbackInit(void){
    /* CMD0 with CS low enters SPI mode. Leave the SD in idle, deselected:
     * no filesystem, ACMD41, OCR, or sector I/O is needed by this game.
     * This is required even when the bootloader normally initializes it. */
    PORTA|=_BV(PA4);DDRA|=_BV(PA4);
    PORTD|=_BV(PD6);DDRD|=_BV(PD6);
    PORTB|=_BV(PB4);DDRB|=_BV(PB4)|_BV(PB5)|_BV(PB7);
    SPCR=_BV(SPE)|_BV(MSTR)|_BV(SPR1)|_BV(SPR0);SPSR=0;
    for(uint8_t i=0;i<10;i++)FrogSpi(255);
    PORTD&=~_BV(PD6);
    FrogSpi(0x40);
    for(uint8_t i=0;i<4;i++)FrogSpi(0);
    FrogSpi(0x95);
    uint8_t response=255;
    for(uint8_t i=0;i<16 && response==255;i++)response=FrogSpi(255);
    PORTD|=_BV(PD6);FrogSpi(255);
    if(response!=1 && response!=255)return false;
    if(!SpiRamInit())return false;
    PORTA&=~_BV(PA4);FrogSpi(1);FrogSpi(0x40);PORTA|=_BV(PA4);
    return true;
}
#endif

/* A single deterministic step, also used for headless resimulation. */
void FrogStep(void){
    if(game.ended){
        if(FF_UZENET() && game.ended==6){
            for(uint8_t i=0;i<2;i++)if(!Frogs[i].Wait){
                uint16_t pressed=JoyVal[i]&~OldJoyVal[i];
                if(pressed&BTN_UP)Frogs[i].AIState=0;
                if(pressed&BTN_DOWN)Frogs[i].AIState=1;
                if(pressed&(BTN_A|BTN_START))Frogs[i].Wait=1+Frogs[i].AIState;
            }
            if(Frogs[0].Wait==2 || Frogs[1].Wait==2 || (Frogs[0].Wait && Frogs[1].Wait))
                game.ended=7;
        }else{
            game.ended++;
            if(FF_UZENET() && game.ended==12 && Frogs[0].Wait==1 && Frogs[1].Wait==1){
                /* The decision is now beyond the four-frame prediction window.
                 * Reset inside the deterministic step so replay can cross it. */
                memset(Frogs,0,sizeof Frogs);memset(Flies,0,sizeof Flies);
                ResetLogic();TimeSeconds=90;FF_SET_TIME_SUB(0);game.ended=0;
            }
        }
        return;
    }
    if(FF_UZENET()){
        /* Test each pad independently: two players holding one button each
         * must not manufacture a quit chord. */
        if((JoyVal[0]&(BTN_START|BTN_SELECT))==(BTN_START|BTN_SELECT) ||
           (JoyVal[1]&(BTN_START|BTN_SELECT))==(BTN_START|BTN_SELECT)){
            Frogs[0].Wait=Frogs[1].Wait=2;game.ended=7;return;
        }
    }
    UpdateFrogs();CheckFlies();UpdateFlies();
    if(!(TimeSeconds|FF_TIME_SUB()) && !(Frogs[0].State&JUMPING) && !(Frogs[1].State&JUMPING)){
        game.ended=1;
        Frogs[0].Wait=Frogs[1].Wait=Frogs[0].AIState=Frogs[1].AIState=0;
    }
    if(TimeSeconds|FF_TIME_SUB()){
        if(FF_TIME_SUB())TimeState--;
        else{TimeSeconds--;FF_SET_TIME_SUB(59);}
    }
}

static uint8_t round_menu;
static void FrogStage(void){
    SetTileTable(StageTilesOpt);
    DrawMapRLE(0,0,StageMapRle);
    SetTile(TIMEX+1,TIMEY,188);
}
static void FrogDraw(void){
    if(FF_UZENET() && game.ended>=6){
        if(!round_menu)return; /* Scores must finish before drawing votes. */
        if(round_menu==128){
            HideSprites();
            rtl_RamifyFont(0,PSTR("ACDEILNOPQRSTUVWXY"),MENU_FILL_COLOR,0xFF);
            RamifyMenuTiles();DrawMenu(1,6,27,13);
            rtl_Print(10,8,PSTR("ROUND OVER"));
            __asm__ __volatile__(".global frog_round_menu\nfrog_round_menu:" ::: "memory");
            for(uint8_t i=0;i<2;i++){
                uint8_t x=4+15*i;
                rtl_Print(x,12,PSTR("CONTINUE"));rtl_Print(x,14,PSTR("QUIT"));
            }
            rtl_Print(5,18,PSTR("UP DOWN   A SELECT"));
            DDRC=255;
        }
        uint8_t state=129|(Frogs[0].AIState<<1)|(Frogs[1].AIState<<2)|
            (Frogs[0].Wait<<3)|(Frogs[1].Wait<<5);
        if(state!=round_menu)for(uint8_t i=0;i<2;i++){
            uint8_t x=2+15*i;
            MenuSetTile(x,12,5);MenuSetTile(x,14,5);
            rtl_Print(x,12+2*Frogs[i].AIState,PSTR("X"));
            for(uint8_t j=0;j<5;j++)MenuSetTile(x+2+j,16,5);
            if(Frogs[i].Wait)rtl_Print(x+2,16,PSTR("READY"));
        }
        round_menu=state;return;
    }
    if(round_menu){FrogStage();round_menu=0;}
    uint8_t elapsed=90-TimeSeconds;
    if(elapsed)elapsed--;
    uint8_t fade=elapsed/11;
    if(fade>7)fade=7;
    /* Leave the kernel's asynchronous opening FadeIn in control until the
     * first day/night transition. Reasserting palette zero cancels the fade. */
    if(fade)DDRC=pgm_read_byte(CustomFadeTable+fade);
    Render();
}

void GameLoop(){

	GameFlags &= (uint8_t)~GF_IN_GUI;
	if(!FF_DEMO())
		StartSong(TitleSong);

	if(FF_UZENET()){
		/* Matchmaking supplies the canonical slot and shared seed.  Reset the
		 * game PRNG here so any title/lobby animation randomness is irrelevant. */
		GameFlags |= GF_TWO_PLAYER;
		GameFlags &= (uint8_t)~(GF_FLY_SIDE|GF_CHEAT0|GF_CHEAT1);
		/* ResetLogic historically leaves velocity, frame, chain and inactive
		 * fly positions from the preceding demo/game. Normalize all of them. */
		memset(Frogs,0,sizeof Frogs);
		memset(Flies,0,sizeof Flies);
		seedprng(UzeNet_GetSeed());
		OldJoyVal[0] = OldJoyVal[1] = JoyVal[0] = JoyVal[1] = 0;
	}

	FadeIn(3,false);
	ResetLogic();

	FrogStage();round_menu=0;

	TimeSeconds = 90;
	game.ended=0;
#if WITH_UZENET
	if(FF_UZENET() && !FrogRollbackInit()){UzeNet_ForceError();return;}
#endif
	FF_SET_TIME_SUB(0);
	if(FF_UZENET())
		UzeNet_BeginRound();

//Frogs[0].Score = 39;

	while (1){

#if WITH_UZENET
        if(FF_UZENET()){
            /* Use the foreground part of the wait for repairs. Live grants
             * still wait for the next video boundary, at most one per loop. */
            FFInput_Poll();
            ClearVsyncFlag();
            uint16_t p0,p1;
            do {
                if(game.ended==6 && !round_menu && UzeNet_ScoreReady()){
                    /* High-score screens reuse entity RAM. Keep the settled
                     * canonical state outside the eight rollback slots. */
                    SpiRamWriteFrom(0,512,&game,sizeof game);
                    GameOver();HighScoreScreen();
                    while(FFInput_Read(0))WaitVsync(1);
                    SpiRamReadInto(0,512,&game,sizeof game);
                    UzeNet_ResumeRound();
                    FrogStage();round_menu=128;
                }
                UzeNet_QueueInput(FFInput_Read(0));
                UzeNet_Update();
                if(UzeNet_HasError())break;
                if(!GetVsyncFlag() && !UzeNet_HasRepair())continue;
                if(!UzeNet_ExchangeInputs(FFInput_Read(0),&p0,&p1))continue;
                OldJoyVal[0]=JoyVal[0];OldJoyVal[1]=JoyVal[1];
                JoyVal[0]=p0;JoyVal[1]=p1;
                FrogStep();
                __asm__ __volatile__(".global frog_logic_done\nfrog_logic_done:\nnop" ::: "memory");
                UzeNet_CompleteFrame();
                __asm__ __volatile__(".global frog_network_step_done\nfrog_network_step_done:\nnop" ::: "memory");
            }while(frog_replaying || (!GetVsyncFlag() &&
                    (!FF_ROLLBACK_BLANK || render_lines_count)));
            /* Mode 3 draws its full configured height when entered. Enabling
             * it partway through a blank field would overrun the field. The
             * vsync counter still runs with zero visible lines (the render
             * flag does not), so re-enable only at the next field boundary. */
            if(FF_ROLLBACK_BLANK && !render_lines_count){
                uint16_t tick=GetVsyncCounter();
                while(GetVsyncCounter()==tick)UzeNet_Pump();
                render_lines_count=FRAME_LINES;
            }
            if(UzeNet_HasError()){SetSpriteVisibility(true);break;}
            FrogDraw();
            SetSpriteVisibility(true);
            if(game.ended>=12)break; /* Confirmed quit; Continue resets inside FrogStep. */
            continue;
        }
#endif

		WaitVsync(1);
        FrogStep();FrogDraw();
        if(game.ended)break;
		if(FF_DEMO_ABORT())
			break;

		/* A local pause would let one peer advance while the other is stopped.
		 * Keep pause local-only until it becomes a synchronized Room command. */
		if(!FF_UZENET()){
			for(uint8_t i=0;i<MAXPLAYERS;i++){
				if((JoyVal[i] & BTN_START) && !(OldJoyVal[i] & BTN_START)){
					PauseMenu();
					break;
				}
			}
		}
	}

}

void UpdateFrogs(){

	for(uint8_t i=0;i<MAXPLAYERS;i++){
		if(Frogs[i].InvincibleTimer){Frogs[i].InvincibleTimer--;}
		if(Frogs[i].Wait)		{Frogs[i].Wait--;}
		if(Frogs[i].BlinkTime)	{Frogs[i].BlinkTime--;}
		else					{Frogs[i].BlinkTime = (40)+(prng()&0xA0);}

		if(Frogs[i].y == FROGY)
			Frogs[i].Chain = 0;

		if(!Frogs[i].InvincibleTimer && (Frogs[!i].State & STOMPING) && !Frogs[!i].Wait){//we aren't immune, other frog is stomping and done with the spin part
			if(!(	(Frogs[!i].x > Frogs[i].x+14) ||
					(Frogs[!i].x+14 < Frogs[i].x) ||
					(Frogs[!i].y+8 > Frogs[i].y)  ||
					(Frogs[!i].y+16 < Frogs[i].y))){//got hit by the other frog
							FFTriggerPCM(SFX_FROG,30+(CosmeticRandom()%3),200);
						if(Frogs[i].State & (STUNNED|SWIMMING)){//do nothing

						}else if(Frogs[i].y < FROGY-24){//we are in the air, we don't get stunned, but we do fall downwards. We keep x momentum but lose all steering this jump
							Frogs[i].State = ((Frogs[i].State & FACING)|DROPPING);
							//Frogs[i].AIState = DROPPING;//AITODO
						}else if(Frogs[i].y < FROGY){//just barely off the ground, gets pummelled!
							Frogs[i].y += STOMPVELOCITY;
							if(Frogs[i].y >= FROGY){
								Frogs[i].y = FROGY;
								//STOP FORWARD MOMENTUM
							}
							Frogs[i].State = ((Frogs[i].State & FACING)|DROPPING);
							//score is added in DROPPING state below
							//Frogs[i].AIState = DROPPING;//AITODO
						}else{//TODO, check for already stunned, turning should finish turning first, etc.
							Frogs[i].State = STUNNED|(Frogs[i].State&FACING);
							Frogs[i].AIState = AI_STUNNED;
							Frogs[i].Wait = STUNTIME;
							Frogs[i].InvincibleTimer = 254;//this will get set to 48 when stun is done
							Frogs[!i].Score += STOMPSCORE;//too easy to cheat when playing 1player in a 2 player game for high score? Due to timer max would be ~30 pts in 1:30
						}
					}
		}

		if((Frogs[i].State & STUNNED)){//

			if(!Frogs[i].Wait){//done being stunned
				Frogs[i].InvincibleTimer = 48;//frog is immune from being immediately restunned
				Frogs[i].State ^= STUNNED;
				Frogs[i].AIState = AI_SIT;
				Frogs[i].State |= SITTING;
			}else{
				/* Sample this tick's gameplay entropy without input-dependent draws. */
				if((JoyVal[i] & (BTN_A|BTN_B|BTN_X|BTN_Y)) && !(OldJoyVal[i] & (BTN_A|BTN_B|BTN_X|BTN_Y)) && !(prng_state&4)){
					if(Frogs[i].Wait < 6)
						Frogs[i].Wait = 0;
					else
						Frogs[i].Wait -= 6;
				}
				Frogs[i].Frame = 6+((Frogs[i].Wait/8)%3);
				continue;
			}
		}

		if((Frogs[i].y < FROGY) && !(Frogs[i].State & STOMPING)){//can stomp
			if(JoyVal[i] & BTN_DOWN && !(OldJoyVal[i] & BTN_DOWN)){
				FFTriggerFx(SFX_STOMP);
				Frogs[i].Wait = STOMPSPINTIME;
				Frogs[i].State = STOMPING|(Frogs[i].State & FACING);
			}
		}

		if(Frogs[i].State & STOMPING){
			if(Frogs[i].Wait)//still spinning
				Frogs[i].Frame = 12+4-((Frogs[i].Wait+((STOMPSPINTIME/4)-1))/(STOMPSPINTIME/4));
			else{//dropping
				Frogs[i].Frame = 12;
				Frogs[i].y += 8;
				if(Frogs[i].y >= FROGY){//landed
					FFTriggerFx(SFX_SMASH);
					Frogs[i].y = FROGY;
					Frogs[i].State ^= STOMPING;
					Frogs[i].State |= SITTING;
					Frogs[i].AIState = AI_CENTER;
				}
			}
		}

		if(Frogs[i].State & SWIMMING){//can only go to SITTING
			if((JoyVal[i]&(LICK_BUTTON|JUMP_BUTTON)) && !(OldJoyVal[i]&(LICK_BUTTON|JUMP_BUTTON)))//player can swim faster by pushing buttons
				Frogs[i].Wait = 0;
				Frogs[i].Frame = 2;
			if(!Frogs[i].Wait){
				if(JoyVal[i] & BTN_LEFT){
					Frogs[i].State &= ~FACING;
					if(Frogs[i].x > SCREENLEFT)
						Frogs[i].x--;
				}else if(JoyVal[i] & BTN_RIGHT){
					Frogs[i].State |= FACING;
					if(Frogs[i].x < SCREENRIGHT-16)
						Frogs[i].x++;
				}

				if((Frogs[i].x >= LEFTEDGE && Frogs[i].x <= MIDDLELEFT) || (Frogs[i].x >= MIDDLERIGHT && Frogs[i].x <= RIGHTEDGE)){
					Frogs[i].State ^= SWIMMING;
					Frogs[i].State |= SITTING;
					Frogs[i].AIState = AI_CENTER;
					Frogs[i].Wait = LANDWAIT;
				}else
					Frogs[i].Wait = SWIMWAIT;
			}
		}
//DrawNumber(Frogs[i].State,(i*5)+4,SCREEN_TILES_V-1,0);
///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
		if((Frogs[i].State & SITTING)){//outcomes:turning,hop----jump,leap handled later
			Frogs[i].Frame = 0;
			Frogs[i].xFrac = 0;
			Frogs[i].yFrac = 0;
			Frogs[i].xVel = 0;
			Frogs[i].yVel = 0;
			Frogs[i].TongueTime = 0;
			if(TimeSeconds | FF_TIME_SUB()){//!Frogs[i].Wait){//don't update yet if we just: got out of the water,landed,hopped
				if((Frogs[i].State & FACING)){//looking right
					if((JoyVal[i] & BTN_LEFT)){//looking right, wanting to look left
						//Frogs[i].Facing = 0;
						Frogs[i].State ^= SITTING;
						Frogs[i].State |= TURNING;
						Frogs[i].Wait = TURNWAIT;
					}else if((JoyVal[i] & BTN_RIGHT) && !Frogs[i].Wait){
						Frogs[i].State ^= SITTING;
						Frogs[i].State |= HOPPING;
					}
				}else{//looking left
					if((JoyVal[i] & BTN_RIGHT)){//looking left, wanting to look right
						Frogs[i].State ^= SITTING;
						Frogs[i].State |= TURNING;
						Frogs[i].Wait = TURNWAIT;
					}else if((JoyVal[i] & BTN_LEFT) && !Frogs[i].Wait){
						Frogs[i].State ^= SITTING;
						Frogs[i].State |= HOPPING;
					}
				}
			}//Frogs[i].Wait
		}
///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
		if(Frogs[i].State & TURNING){
			if(!Frogs[i].Wait){
				Frogs[i].State ^= (TURNING|FACING);
				Frogs[i].State |= SITTING;
			}else{
			//	Frogs[i].Frame = (9+3)-((Frogs[i].Wait+((TURNWAIT/3)-1))/(TURNWAIT/3));
			Frogs[i].Frame = 9+1;
			}
		}		
///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
		if(Frogs[i].State & (SITTING|TURNING|HOPPING)){//outcomes:jump
			if((JoyVal[i] & JUMP_BUTTON) && !(OldJoyVal[i] & JUMP_BUTTON)){
				Frogs[i].State = (JUMPING|(Frogs[i].State & FACING));
				//Frogs[i].AIState = AI_JUMP;//AI_CENTER WILL SOMETIMES JUMP, SO AI HAS TO SET THIS ITSELF
				Frogs[i].yVel = JUMPINITIALACCELERATION;
				Frogs[i].xVel = JUMPINITIALXMOMENTUM;
				FFTriggerPCM(SFX_FROG,23+(CosmeticRandom()%3),180);
			}
		}

		if(Frogs[i].State & HOPPING){//can't do anything but finish our hop
			Frogs[i].Frame = 1;
			/* TongueTime is unused while HOPPING. Sitting resets it to zero,
			 * so it can carry the 0..7 hop phase without another Frog byte. */
			if(++Frogs[i].TongueTime == HOPLENGTH){
				Frogs[i].Wait = HOPWAIT;
				Frogs[i].y		= FROGY;
				Frogs[i].State ^= HOPPING;
				Frogs[i].State |= SITTING;
			}else{
				if(!(Frogs[i].State & FACING) && Frogs[i].x > SCREENLEFT)
						Frogs[i].x--;
				else if((Frogs[i].State & FACING) && Frogs[i].x < (SCREENRIGHT - 16))
						Frogs[i].x++;
				Frogs[i].y = FROGY-pgm_read_byte(&HopWave[Frogs[i].TongueTime]);
			}

		}else if(Frogs[i].State & JUMPING){
			Frogs[i].Frame = 1;
			if(!(JoyVal[i] & JUMP_BUTTON) || (Frogs[i].State & JUMPQUIT) || (Frogs[i].y <= ((Frogs[i].State & LOW_JUMP_CEILING) ? DOUBLEJUMPCEILING : JUMPMAXHEIGHT))){
				Frogs[i].State |= JUMPQUIT;
				if(Frogs[i].yVel > GRAVITYPERTICK<<1)
					Frogs[i].yVel -= GRAVITYPERTICK<<1;
				else
					Frogs[i].yVel = 0;

				if(!Frogs[i].yVel){
					Frogs[i].State = ((Frogs[i].State & (FACING|DOUBLEJUMPED))|FALLING);
					Frogs[i].yFrac = 0;
					//if(Frogs[i].y < JUMPMAXHEIGHT)
					//	Frogs[i].y = JUMPMAXHEIGHT;
				}
			}else{//still climbing
				Frogs[i].yVel += JUMPACCELERATIONPERTICK;
				Frogs[i].yVel -= (GRAVITYPERTICK>>2);
				if(Frogs[i].yVel > JUMPMAXACCELERATIONPERTICK)
					Frogs[i].yVel = JUMPMAXACCELERATIONPERTICK;
				uint16_t yAccum = (uint16_t)Frogs[i].yFrac + (uint16_t)Frogs[i].yVel;
				Frogs[i].y -= (uint8_t)(yAccum >> 8);//add whole units
				Frogs[i].yFrac = (uint8_t)yAccum;//save fractional remainder
			}
		}
		
		if(Frogs[i].State & (FALLING|DROPPING)){
			if(Frogs[i].State & FALLING){
				Frogs[i].yVel += GRAVITYPERTICK;
				if(Frogs[i].yVel > GRAVITYMAXPERTICK)
					Frogs[i].yVel = GRAVITYMAXPERTICK;
			}else{//dropping
				Frogs[i].yVel += GRAVITYPERTICK*3;
				if(Frogs[i].yVel > GRAVITYMAXPERTICK*6)
					Frogs[i].yVel = GRAVITYMAXPERTICK*6;
			}
			uint16_t yAccum = (uint16_t)Frogs[i].yFrac + (uint16_t)Frogs[i].yVel;
			Frogs[i].y += (uint8_t)(yAccum >> 8);
			Frogs[i].yFrac = (uint8_t)yAccum;

			if(Frogs[i].y >= FROGY){
				Frogs[i].y = FROGY;
				Frogs[i].yFrac = 0;
				Frogs[i].yVel = 0;
				if(Frogs[i].State & DROPPING){//got hit by a stomp while in the air
					Frogs[i].State = ((Frogs[i].State&FACING)|STUNNED);
					Frogs[!i].Score += STOMPSCORE;
					Frogs[i].AIState = AI_STUNNED;
					Frogs[i].Wait = STUNTIME;
					Frogs[i].InvincibleTimer = 254;//this will get set to 48 when stun is done
				}else{//falling
					Frogs[i].State = ((Frogs[i].State&FACING)|SITTING);
					Frogs[i].AIState = AI_CENTER;
				}
			}

			//check if we did a double jump
			if(!(Frogs[i].State & DOUBLEJUMPED) && Frogs[i].yVel < DOUBLEJUMPVELOCITYWINDOW && (JoyVal[i]&JUMP_BUTTON) && !(OldJoyVal[i]&JUMP_BUTTON)){
				Frogs[i].State = (JUMPING|DOUBLEJUMPED|LOW_JUMP_CEILING|(Frogs[i].State & FACING));
				//Frogs[i].AIState = AI_JUMP;
				Frogs[i].yVel = JUMPINITIALACCELERATION;
				Frogs[i].xVel = JUMPINITIALXMOMENTUM;
				FFTriggerFx(SFX_JUMP1);
			}
		}
		
		if((Frogs[i].State & (JUMPING|FALLING))){//can steer
			bool side = (Frogs[i].x < (SCREEN_TILES_H*TILE_WIDTH)/2);
			if(!(Frogs[i].State & FACING)){//looking left
				if(JoyVal[i] & BTN_LEFT){
					Frogs[i].xVel += STEERACCELERATION;
					if(Frogs[i].xVel > STEERMAXACCELERATION)
						Frogs[i].xVel = STEERMAXACCELERATION;
				}else if(JoyVal[i] & BTN_RIGHT){
					if(Frogs[i].xVel < STEERACCELERATION){
						Frogs[i].xVel = 0;
						Frogs[i].State |= FACING;
					//	Frogs[i].xFrac = 0;
					}else
						Frogs[i].xVel -= STEERACCELERATION; 
				}
			}else{//looking right
				if(JoyVal[i] & BTN_RIGHT){
					Frogs[i].xVel += STEERACCELERATION;
					if(Frogs[i].xVel > STEERMAXACCELERATION)
						Frogs[i].xVel = STEERMAXACCELERATION;
				}else if(JoyVal[i] & BTN_LEFT){
					if(Frogs[i].xVel < STEERACCELERATION){
						Frogs[i].xVel = 0;
						Frogs[i].State ^= FACING;
					//	Frogs[i].xFrac = 0;
					}else
						Frogs[i].xVel -= STEERACCELERATION; 
				}
			}

			//check for wall jump
			if(JoyVal[i] & JUMP_BUTTON && !(OldJoyVal[i] & JUMP_BUTTON)){
				if((Frogs[i].x < 2 && (Frogs[i].State & FACING)) || (Frogs[i].x > (SCREEN_TILES_H*TILE_WIDTH)-((TILE_WIDTH*2)+2) && !(Frogs[i].State & FACING))){
					Frogs[i].State = (JUMPING|LOW_JUMP_CEILING|(Frogs[i].State & FACING));
					Frogs[i].xVel = JUMPINITIALXMOMENTUM*4;
					Frogs[i].yVel = JUMPINITIALACCELERATION;
						FFTriggerFx(SFX_JUMP1);
				}
			}
			//HACK
			if(Frogs[i].xVel == 0){
				if(JoyVal[i] & BTN_RIGHT)
					Frogs[i].State |= FACING;
				else if(JoyVal[i] & BTN_LEFT)
					Frogs[i].State &= (uint16_t)~FACING;
			}

			
			uint16_t xAccum = (uint16_t)Frogs[i].xFrac + (uint16_t)Frogs[i].xVel;
			if(Frogs[i].State & FACING)//right
				Frogs[i].x += (uint8_t)(xAccum >> 8);
			else
				Frogs[i].x -= (uint8_t)(xAccum >> 8);

			Frogs[i].xFrac = (uint8_t)xAccum;//save lower byte



			if(true){
				if(Frogs[i].x >= (SCREEN_TILES_H*TILE_WIDTH)-15){//passed through the screen border
					Frogs[i].xFrac = 0;
					Frogs[i].xVel = 0;
					if(side)
						Frogs[i].x = 0;
					else
						Frogs[i].x = (SCREEN_TILES_H*TILE_WIDTH)-16;
				}
			}

		}

		if((Frogs[i].State & (JUMPING|FALLING)) && !Frogs[i].Wait){//check lick
			if((!(Frogs[i].State & TONGUEING)) && (JoyVal[i] & LICK_BUTTON) && !(OldJoyVal[i] & LICK_BUTTON)){
				Frogs[i].State |= TONGUEING;
				Frogs[i].TongueTime = 0;
				FFTriggerFx(SFX_TONGUE1+(CosmeticRandom()&1));
			}
		}

		if(Frogs[i].State & TONGUEING){//update tongue
			if((++Frogs[i].TongueTime == LICKLENGTH) || !(Frogs[i].State & (JUMPING|FALLING))){
				Frogs[i].State ^= TONGUEING;
				Frogs[i].Wait = TONGUEWAIT;
			}
		}


		if(Frogs[i].y >= FROGY && !(Frogs[i].State & SWIMMING)){
			if(Frogs[i].x < LEFTEDGE || (Frogs[i].x > MIDDLELEFT && Frogs[i].x < MIDDLERIGHT)	|| Frogs[i].x > RIGHTEDGE){
				Frogs[i].State = SWIMMING|(Frogs[i].State & FACING);
				Frogs[i].AIState = AI_SWIM;
				FFTriggerFx(SFX_WATER);
			}
		}
	}

}





inline void CheckFlies(){

	for(uint8_t i=0;i<2;i++){
		if(!(Frogs[i].State  & TONGUEING))
			continue;
		for(uint8_t j=0;j<MAXFLIES;j++){
			if(!FF_FLY_ACTIVE(j) || !FF_FLY_ALIVE(j))
				continue;
			uint8_t w = pgm_read_byte(&TongueLength[Frogs[i].TongueTime >> 1])+(FF_CHEAT(i)*24);
			int16_t x1 = (int16_t)((Frogs[i].State & FACING)?(Frogs[i].x+16):(Frogs[i].x-w));
			if(	(Frogs[i].y+6 < Flies[j].y) ||
				(Frogs[i].y+4 > Flies[j].y+8) ||
				(x1 > Flies[j].x+8) ||
				(x1+w < Flies[j].x))
				continue;
			/* Catching a fly must not shift any other fly's random stream. */
			Flies[j].RebirthTimer = ((prng_state ^ j)%140)+20;//kill fly
			Frogs[i].Chain++;
			Frogs[i].Score += Frogs[i].Chain*2;
			FFTriggerFx(SFX_GRAB1);
		}
	}	

}



inline void UpdateFlies(){

	if((uint16_t)(prng()&0x1FF) == 0x1FF)
		GameFlags ^= GF_FLY4;

	uint8_t flyCount = FF_FLY_COUNT();
	for(uint8_t i=0;i<MAXFLIES;i++){
		/* Fixed draw schedule: catches never shift other slots' entropy. */
		uint16_t rnd = prng() & 1023u;
		if(!FF_FLY_ACTIVE(i)){
			if(i == flyCount-1){//we want another fly for a while
				Flies[i].RebirthTimer = 1;
			}else
				continue;
		}
		if(!FF_FLY_ALIVE(i)){//waiting to come back to life
			if(!(--Flies[i].RebirthTimer)){
				if(i == flyCount){//we want 1 less fly, for now
					Flies[i].RebirthTimer = FLY_INACTIVE;
					continue;
				}
				if(rnd&1u){
					Flies[i].x = SCREENLEFT;
					Flies[i].RebirthTimer = FLY_ALIVE_RIGHT;
				}else{
					Flies[i].x = SCREENRIGHT - 8;
					Flies[i].RebirthTimer = FLY_ALIVE_LEFT;
				}
				Flies[i].y = FLYY;
			}else
				continue;
		}

//		Flies[i].FlyTime++;
		if(rnd > 1021){
			Flies[i].RebirthTimer ^= FLY_ALIVE_RIGHT;
		}else{
			uint8_t edge;
			if(FF_FLY_FACING(i)){
				Flies[i].x++;
				edge = SCREENRIGHT-8;
			}else{
				Flies[i].x--;
				edge = SCREENLEFT;
			}
			if(Flies[i].x == edge){
				Flies[i].RebirthTimer = (rnd%140)+20;//kill fly
				continue;
			}
		}
		if(Flies[i].y < FLYY-FLYRANGE)
			Flies[i].y++;
		else if(Flies[i].y > FLYY+FLYRANGE)
			Flies[i].y--;
		else{
			if(rnd < (1024/2))//(prng()%2000) < 1000)
				Flies[i].y--;
			else
				Flies[i].y++;
		}
	}

}

void __attribute__((noinline)) ResetLogic(){

	for(uint8_t i=0;i<2;i++){
		Frogs[i].Score = 0;
		Frogs[i].x					= (!i)?FROG1X:FROG2X;
		Frogs[i].y					= FROGY;
		(Frogs[i].State 			= (SITTING|((!i)*FACING)));
		Frogs[i].TongueTime			= 0;
		Frogs[i].AIState			= AI_SIT;
		Frogs[i].Wait				= 0;
		Frogs[i].BlinkTime			= prng();
		Frogs[i].InvincibleTimer 	= 0;
	}
	GameFlags &= (uint8_t)~GF_FLY4; /* start each round with three flies */
	for(uint8_t i=0;i<MAXFLIES;i++){
		Flies[i].RebirthTimer = FLY_INACTIVE;
		if(i<3)
			Flies[i].RebirthTimer = prng()%60;
	}

}

#if RAM_TILE_PROFILE
extern uint8_t free_tile_index;
static uint8_t RamTilePeak;
#endif

void VsyncRoutine(){
#if RAM_TILE_PROFILE
	/* Post-VSync runs after Mode 3 ProcessSprites(), so free_tile_index is the
	 * number of RAM tiles consumed by the just-composited frame. */
	if(free_tile_index > RamTilePeak)
		RamTilePeak = free_tile_index;
	*debug_port1 = free_tile_index;
	*debug_port2 = RamTilePeak;
#endif
	/* Keep the post-VSync ISR path lightweight. Network gameplay owns
	 * JoyVal/OldJoyVal and pumps/parses UART in foreground GameLoop code. */
	if(!FF_UZENET() || FF_IN_GUI())
		UpdatePads();
}





void main(){

#if false
	for(uint8_t i=0;i<NUMAIVARS;i++)//start with random noise, let "evolution" improve it over time for unattended optimization
		bestaivars[i] = aivars[i] = pgm_read_byte(&basegenes[i]);
		//interesting note here, the evolution weights worked out to be inferior to values that I "intelligently designed"
		//just points to the crummy evolution system I made, maybe I was impatient and perhaps even a Deist again, who knows..,
#endif

	DDRC = 0;
	UzeNet_Init();
	GameFlags |= (GF_MUSIC_ON | GF_SOUNDS_ON);
	InitMusicPlayer(patches);
	SetTileTable(TitleTilesOpt);
	SetSpritesTileTable(SpriteTilesOpt);
	SetMasterVolume(255);
	seedprng(0xDEADUL);
	SetUserPostVsyncCallback(&VsyncRoutine);
	GameFlags |= GF_IN_GUI;
	while(!Intro()){UzeNet_Pump();WaitVsync(1);}

	while(1){
		TitleScreen();
		bool networkGame = FF_UZENET();
		if(networkGame)UzeNetNames();
		GameLoop();
		if(networkGame && !UzeNet_HasError())UzeNet_EndRound();
#if false
		DrawBestGeneration();//ai evolution
#else
		if(networkGame && UzeNet_HasError()){
			UzeNetErrorScreen();
			UzeNet_Stop();
			FF_DEMO_CLEAR();
			continue;
		}
		if(networkGame){
			/* END has retired the match; reset the module to saved AT/TCP mode. */
			UzeNet_Stop();
			FF_DEMO_CLEAR();
		}else{GameOver();HighScoreScreen();}
#endif
	}

}

uint8_t EEPromScore(uint8_t slot, bool direction, uint8_t *dat, uint8_t mag){

	struct EepromBlockStruct *ebs = (struct EepromBlockStruct *)GUI_SCRATCH_BASE;
	ebs->id = FF_EEPROM_ID;

	if(EepromReadBlock(ebs->id, ebs)){//doesn't exist, try to make it
		for(uint8_t i=0;i<30;i++)
			ebs->data[i] = pgm_read_byte(&EEPROMdefault[i]);

		EepromWriteBlock(ebs);
	}
//return;
	if(EepromReadBlock(ebs->id, ebs) == 0){//it exists
		if(!direction){//read
			memcpy(dat,ebs->data+slot*6,6);
			return slot;
		}else{//write
			memcpy(ebs->data+slot*6,dat,5);

			ebs->data[(slot*6)+5] = mag;//score magnitude
			EepromWriteBlock(ebs);
		}
	}else if(!direction){
		memcpy_P(dat,PSTR("ERROR"),6);
		return 1;
	}
	return 0;

}


inline void UpdatePads(){

	OldJoyVal[0] = JoyVal[0];
	OldJoyVal[1] = JoyVal[1];

	if(!FF_IN_GUI() && FF_DEMO() && (FFInput_Read(0) || FFInput_Read(1))){
		FF_DEMO_STOP();
		return;
	}

	if(FF_DEMO() && !FF_IN_GUI())
		JoyVal[0] = ProcessAI(0);
	else
		JoyVal[0] = FF_IN_GUI() ? FFInput_ReadUI(0) : FFInput_Read(0);

	if((FF_DEMO() || !FF_TWO_PLAYER()) && !FF_IN_GUI())
		JoyVal[1] = ProcessAI(1);
	else
		JoyVal[1] = FF_IN_GUI() ? FFInput_ReadUI(1) : FFInput_Read(1);

}
