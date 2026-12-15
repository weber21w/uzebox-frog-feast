static inline void MenuSetTile(uint8_t x, uint8_t y, uint8_t tile){
	vram[(uint16_t)y*VRAM_TILES_H+x] = PAUSE_MENU_RAM_START + tile;
}

static void RamifyMenuTiles(){
	uint16_t base = (uint16_t)PAUSE_MENU_RAM_START << 6;

	/* Raw seeds are menu tiles 0, 2 and 4. */
	for(uint8_t seed=0; seed<3; seed++){
		uint16_t src = (uint16_t)seed << 6;
		uint16_t dst = base + ((uint16_t)(seed << 1) << 6);
		for(uint8_t p=0; p<64; p++)
			ram_tiles[dst+p] = pgm_read_byte(&MenuCoreTilesOpt[src+p]);
	}

	/* Tiles 1 and 3 are mirrored 0 and 2. */
	for(uint8_t tile=0; tile<=2; tile+=2){
		uint16_t src = base + ((uint16_t)tile << 6);
		uint16_t dst = src + 64;
		for(uint8_t row=0; row<8; row++)
			for(uint8_t col=0; col<8; col++)
				ram_tiles[dst+(row<<3)+col] = ram_tiles[src+(row<<3)+(7-col)];
	}
	/* Tile 3 has three intentional asymmetric outline pixels. */
	ram_tiles[base+(3*64)+(6*8)+7] = 0x20;
	ram_tiles[base+(3*64)+(7*8)+6] = 0x10;
	ram_tiles[base+(3*64)+(7*8)+7] = 0x20;

	/* Tile 5 is solid; tiles 6/7 are repeated mirrored edge rows. */
	for(uint8_t p=0; p<64; p++)
		ram_tiles[base+(5*64)+p] = MENU_FILL_COLOR;
	for(uint8_t row=0; row<8; row++){
		for(uint8_t col=0; col<8; col++){
			uint8_t v = pgm_read_byte(&MenuEdgeRowOpt[col]);
			ram_tiles[base+(6*64)+(row<<3)+col] = v;
			ram_tiles[base+(7*64)+(row<<3)+(7-col)] = v;
		}
	}

	/* Tiles 8/9 consist solely of solid-color scanlines. */
	for(uint8_t tile=0; tile<2; tile++){
		for(uint8_t row=0; row<8; row++){
			uint8_t v = pgm_read_byte(&MenuHorizontalRowsOpt[(tile<<3)+row]);
			for(uint8_t col=0; col<8; col++)
				ram_tiles[base+((uint16_t)(8+tile)<<6)+(row<<3)+col] = v;
		}
	}
}

/* The same border tiles frame both pause and online round choices. */
static void DrawMenu(uint8_t x, uint8_t y, uint8_t w, uint8_t h){
    uint8_t *row = vram + (uint16_t)y*VRAM_TILES_H+x;
    for(uint8_t j=0;j<=h;j++,row+=VRAM_TILES_H){
        uint8_t left=6, middle=5, right=7;
        if(!j){left=0;middle=8;right=1;}
        else if(j==h){left=2;middle=9;right=3;}
        row[0]=PAUSE_MENU_RAM_START+left;
        for(uint8_t i=1;i<w;i++)row[i]=PAUSE_MENU_RAM_START+middle;
        row[w]=PAUSE_MENU_RAM_START+right;
    }
}

/* One intro tick per field: fades never spin waiting for the kernel.
 * The caller keeps input and UART service running between ticks. */
extern bool volatile fadeActive;
static bool Intro(void){
    static uint8_t phase, hold;
    if(!phase){
        CreditScreen();
        FadeIn(3,false);
        phase=1;
    }else if(phase==1){
        if(!fadeActive){hold=120;phase=2;}
    }else if(phase==2){
        if(--hold==0 || (JoyVal[0] & ~OldJoyVal[0]) || (JoyVal[1] & ~OldJoyVal[1])){
            FadeOut(3,false);phase=3;
        }
    }else if(!fadeActive)return true;
    return false;
}

/* Mode 3 can consume RAM tiles 0..8 while compositing the unaligned 16x16 title frog. */
#define TITLE_FONT_RAM_START 9

#if WITH_UZENET
static inline void UzeNetLobbyDraw(UzeNetPhase phase){
	SetTileTable(TitleTilesOpt);
	DrawMapRLE(0,0,TitleMapRle);
	rtl_Print(3,SCREEN_TILES_V-9,PSTR("UZENET"));

	if(phase == UZENET_PHASE_WAITING_PLAYER){
		rtl_Print(3,SCREEN_TILES_V-6,PSTR("WAITING"));
		rtl_Print(3,SCREEN_TILES_V-4,PSTR("PLAYER"));
	}else if(phase == UZENET_PHASE_ERROR){
		rtl_Print(3,SCREEN_TILES_V-7,PSTR("ERROR"));
		rtl_Print(3,SCREEN_TILES_V-4,PSTR("A RETRY"));
		rtl_Print(3,SCREEN_TILES_V-2,PSTR("B CANCEL"));
	}else{
		rtl_Print(3,SCREEN_TILES_V-7,PSTR("CONNECTING"));
	}
	if(phase != UZENET_PHASE_ERROR)
		rtl_Print(3,SCREEN_TILES_V-2,PSTR("B CANCEL"));
}

static inline bool UzeNetLobby(){
	UzeNetPhase lastPhase = UZENET_PHASE_OFF;
	HideSprites(); /* Frog storage is borrowed by START until the lobby exits. */
	UzeNet_Start((uint8_t *)Frogs);

	while(1){
		UzeNetPhase phase = UzeNet_GetPhase();
		if(phase != lastPhase){
			UzeNetLobbyDraw(phase);
			lastPhase = phase;
		}

		WaitVsync(1); /* normal GUI pad update still runs in VsyncRoutine */
		UzeNet_Update();
		if(UzeNet_MatchStarted())
			return true;

		if(UzeNet_CanCancel() && (JoyVal[0] & BTN_B) && !(OldJoyVal[0] & BTN_B)){
			rtl_Print(3,SCREEN_TILES_V-6,PSTR("CANCELING"));
			UzeNet_Stop();
			return false;
		}
		if(UzeNet_CanCancel() && UzeNet_HasError() &&
		   (JoyVal[0] & BTN_A) && !(OldJoyVal[0] & BTN_A)){
			UzeNet_Stop();
			UzeNet_Start((uint8_t *)Frogs);
			lastPhase = UZENET_PHASE_OFF;
		}
	}
}

static void UzeNetNames(void){
    HideSprites();
    rtl_RamifyFont(0,highscorecharmap,0xD0,0xFF);
    DrawMapRLE(0,0,TitleMapRle);
    for(uint8_t seat=0;seat<2;seat++){
        rtl_Print(3,14+seat*4,seat?PSTR("PLAYER 2"):PSTR("PLAYER 1"));
        char *name=(char *)Frogs;
        if(UzeNet_ReadName(seat,name))rtl_PrintRam(3,16+seat*4,name);
    }
    for(uint8_t i=0;i<120 && !UzeNet_HasError();i++){UzeNet_Pump();WaitVsync(1);}
}

static inline void UzeNetErrorScreen(){
	GameFlags |= GF_IN_GUI;
	HideSprites();
	FadeOut(2,true);
	rtl_RamifyFont(TITLE_FONT_RAM_START,titlecharmap,0xD0,0xFF);
	SetTileTable(TitleTilesOpt);
	DrawMapRLE(0,0,TitleMapRle);
	rtl_Print(3,SCREEN_TILES_V-7,PSTR("UZENET"));
	rtl_Print(3,SCREEN_TILES_V-5,UzeNet_GetError()==6?PSTR("DESYNC"):
		UzeNet_GetError()==9?PSTR("PLAYER LEFT"):PSTR("CONNECTION LOST"));
	rtl_Print(3,SCREEN_TILES_V-2,PSTR("PRESS START"));
	FadeIn(2,false);
	OldJoyVal[0] = JoyVal[0];
	while(1){
		WaitVsync(1);
		UzeNet_Pump(); /* finish any short command that was in flight */
		if((JoyVal[0] & (BTN_START|BTN_B)) &&
		   !(OldJoyVal[0] & (BTN_START|BTN_B)))
			break;
	}
}
#else
static inline void UzeNetErrorScreen(){}
static inline void UzeNetNames(){}
#endif

void __attribute__((noinline)) TitleScreen(){

	GameFlags |= GF_IN_GUI;//make sure AI doesn't fill pad state
	if(!FF_DEMO())
		StartSong(TitleSong);

	uint8_t cursorpos;
	uint16_t idleticks;
	uint8_t codepos[2]={0,0};
TITLETOP:
	/* START borrows frog storage, including Y and the blink counter. Reset
	 * both on every title entry; an odd Y oscillates around an even target. */
	Frogs[0].y = ((SCREEN_TILES_V-12)*8);
	Frogs[0].BlinkTime = 0;
	rtl_RamifyFont(TITLE_FONT_RAM_START,titlecharmap,0xD0,0xFF);

	OldJoyVal[0] = OldJoyVal[1] = JoyVal[0] = JoyVal[1] = (uint16_t)(BTN_UP|BTN_DOWN|BTN_A|BTN_B|BTN_START|BTN_SELECT);//don't auto trigger something after skipping a demo
	while(1){//title and lobby return loop

		DDRC = 0;
	//	GameFlags &= (uint8_t)~GF_TWO_PLAYER;
		cursorpos = 0;
		idleticks = 0;
		FF_DEMO_CLEAR();
		SetTileTable(TitleTilesOpt);
		DrawMapRLE(0,0,TitleMapRle);
#if WITH_UZENET
		rtl_Print(3,SCREEN_TILES_V-9,PSTR("SELECT:"));
		rtl_Print(3,SCREEN_TILES_V-7,PSTR("1 PLAYER"));
		rtl_Print(3,SCREEN_TILES_V-5,PSTR("2 PLAYERS"));
		rtl_Print(3,SCREEN_TILES_V-3,PSTR("UZENET"));
#else
		rtl_Print(3,SCREEN_TILES_V-7,PSTR("SELECT:"));
		rtl_Print(3,SCREEN_TILES_V-5,PSTR("1 PLAYER"));
		rtl_Print(3,SCREEN_TILES_V-3,PSTR("2 PLAYERS"));
#endif
		FadeIn(3,0);
		__asm__ __volatile__(".global frog_title_ready\nfrog_title_ready:\nnop" ::: "memory");

		while(1){
			CosmeticRandom();
			Frogs[0].State = 1;
#if WITH_UZENET
			Frogs[1].y = ((SCREEN_TILES_V-8)*8)+(cursorpos*16);
#else
			Frogs[1].y = ((SCREEN_TILES_V-6)*8)+(cursorpos*16);
#endif
			if(Frogs[0].y < Frogs[1].y){
				if(Frogs[1].y - Frogs[0].y > 8)
					Frogs[0].y+=4;
				else
					Frogs[0].y += 2;
			}else if(Frogs[0].y > Frogs[1].y){
				if(Frogs[0].y - Frogs[1].y > 8)
					Frogs[0].y-=4;
				else
					Frogs[0].y -= 2;
			}else
				Frogs[0].State = 0;

			spritecount = 0;
			if(!Frogs[0].BlinkTime)
				Frogs[0].BlinkTime = (40)+(CosmeticRandom()&0xA0);
			else
				Frogs[0].BlinkTime--;
			DrawSpriteFrame(STARTX,Frogs[0].y,0+((Frogs[0].BlinkTime<4)*3)+(Frogs[0].State)+16);
			WaitVsync(1);
//JoyVal[0] = BTN_START;OldJoyVal[0] = 0;Frogs[1].AIState = 0;Players=2;SoundsOn=0;//////////////////////////////////////////////////////////////////////
			if(++idleticks > TITLEIDLETIME){FF_DEMO_START();return;
			//	HighScoreScreen();
			//	goto TITLETOP;
			}
			for(uint8_t i=0;i<2;i++){//pads updated in VsyncRoutine
				bool mouse = FFInput_IsMouse(i);
				if(JoyVal[i] && !OldJoyVal[i]){
					if(JoyVal[i] == pgm_read_word(&KonamiCode[codepos[i]])){
						if(++codepos[i] ==(sizeof(KonamiCode)/2) ){
							FFTriggerPCM(SFX_FROG,24,255);
							FadeIn(1,false);
							GameFlags ^= (uint8_t)(GF_CHEAT0 << i);
							codepos[i] = 0;
						}
					}else
						codepos[i] = 0;
				}
				if(JoyVal[i])
					idleticks = 0;
				uint16_t accept = (uint16_t)(BTN_START | (mouse ? BTN_A : 0u));
				if((JoyVal[i] & accept) && !(OldJoyVal[i] & accept)){
					FFTriggerPCM(SFX_FROG,24,180);//FFTriggerFx(SFX_GRAB1);
					if(cursorpos < 2){
						if(cursorpos == 0)
							GameFlags &= (uint8_t)~GF_TWO_PLAYER;
						else{
							Frogs[1].AIState = 0;//disable AI
							GameFlags |= GF_TWO_PLAYER;
						}
						return;
					}
#if WITH_UZENET
					if(cursorpos == 2){
						Frogs[1].AIState = 0;
						/* Online matches are canonical two-player games; local title
						 * cheats must not silently apply to whichever slot we receive. */
						GameFlags &= (uint8_t)~(GF_CHEAT0|GF_CHEAT1);
						GameFlags |= GF_TWO_PLAYER;
						FF_UZENET_START();
						if(UzeNetLobby())
							return;
						FF_DEMO_CLEAR();
						goto TITLETOP;
					}
#endif

				}

				/* Mouse title navigation is vertical: UpdatePads() maps mouse Y
				 * to ordinary UP/DOWN while horizontal motion is ignored here. */
				uint16_t previous = BTN_UP;
				uint16_t next = BTN_DOWN;
				if((JoyVal[i] & previous) && !(OldJoyVal[i] & previous)){
						FFTriggerFx(SFX_GRAB1);
					if(--cursorpos > 254)
#if WITH_UZENET
						cursorpos = 2;
#else
						cursorpos = 1;
#endif
				}else if((JoyVal[i] & next) && !(OldJoyVal[i] & next)){
					FFTriggerFx(SFX_GRAB1);
#if WITH_UZENET
					if(++cursorpos > 2)
#else
					if(++cursorpos > 1)
#endif
						cursorpos = 0;
				}
			}
		}
	}

	FadeOut(1,true);

}


/* High-score code runs after gameplay and hides sprites.  Reuse entity state
 * as transient GUI workspace instead of permanently reserving a RAM tile.
 * Two Frog structs hold the 32-byte EEPROM block / 30-byte row restore; the
 * four compact Fly structs are exactly the 12-byte scrolling line buffer. */
#define GUI_SCRATCH_BASE ((uint8_t *)Frogs)
#define HIGHSCORE_LINE_BUFFER ((uint8_t *)Flies)

inline bool ScrollEntry(uint8_t x, uint8_t y, uint8_t *buffer){

	uint8_t *restore = GUI_SCRATCH_BASE;
	for(uint8_t i=0;i<SCREEN_TILES_H;i++)
		restore[i] = vram[i+(y*VRAM_TILES_H)];

	for(uint8_t i=255-11;i!=x;i++){//pads updated in VsyncRoutine
		if((JoyVal[0] && !(OldJoyVal[0])) || (JoyVal[1] && !(OldJoyVal[1])))
			return true;
		for(uint8_t j=0;j<SCREEN_TILES_H;j++)
			vram[j+(y*VRAM_TILES_H)] = restore[j];
		rtl_PrintRam(i,y,(char *)buffer);
		WaitVsync(1);
	}
	return false;	

}


void __attribute__((noinline)) HighScoreScreen(){

	uint8_t titleBlink = Frogs[0].BlinkTime;
	GameFlags |= GF_IN_GUI;
	FadeOut(3,true);
	HideSprites();
	for(uint8_t i=0;i<64;i++)
		ram_tiles[i] = 0xD1;//generate bg color
	SetTileTable(HighScoreTilesOpt);
	for(uint16_t i=0;i<VRAM_SIZE;i++)
		vram[i] = 0;//point to bg ramtile color
	for(uint8_t y=0;y<6;y++)
		for(uint8_t x=0;x<20;x++)
			vram[(y*VRAM_TILES_H)+x] = RAM_TILES_COUNT;//make the top highlight color
	for(uint8_t y=6;y<SCREEN_TILES_V;y++)
		for(uint8_t x=20;x<SCREEN_TILES_H;x++)
			vram[(y*VRAM_TILES_H)+x] = RAM_TILES_COUNT;//make the bottom highlight color

	DrawMapRLE(24,21,HighScoreMapRle);//just draw the fly as a map, the rest is procedural
	rtl_RamifyFont(1,highscorecharmap,0xD1,0xFF);
	rtl_Print(20,5,PSTR("TOP FROGS"));
	FadeIn(3,true);
	
	uint8_t *stringbuf = HIGHSCORE_LINE_BUFFER;
	for(uint8_t i=0;i<5;i++){
		EEPromScore(i,0,stringbuf,0);
		uint8_t t = stringbuf[5];
		stringbuf[6] = ' ';
		stringbuf[7] = ' ';
		if(t/100)
			stringbuf[8] = (t/100)+'0';
		else
			stringbuf[8] = ' ';
		stringbuf[9] = ((t%100)/10)+'0';
		stringbuf[10] = (t%10)+'0';
		stringbuf[11] = 0;

		if(ScrollEntry(9,9+(i*3),stringbuf))//was button pressed to skip?
			goto HIGHSCOREDONE;
	}

	uint16_t Delay = 0;
	while(1){
		CosmeticRandom();
		WaitVsync(1);//pads updated in VsyncRoutine
	//	for(uint8_t i=0;i<2;i++){
			if((JoyVal[0] && !(OldJoyVal[0])) || (JoyVal[1] && !(OldJoyVal[1]))){
			FFTriggerFx(SFX_GRAB1);
				goto HIGHSCOREDONE;
			}
		//	if(JoyVal[i] && !OldJoyVal[i])
		//		Delay = 10*60;
	//	}
		if(++Delay > 6*60)
			break;
	}
HIGHSCOREDONE:
		FadeOut(3,true);
		Frogs[0].BlinkTime = titleBlink;

}




void CreditScreen(){

	DDRC=0;
	HideSprites();
	for(uint8_t i=0;i<64;i++){
		ram_tiles[(4*64)+i] = 0xD1;
		ram_tiles[(5*64)+i] = 0x69;
	}
	for(uint8_t y=0;y<SCREEN_TILES_V;y++)
		for(uint8_t x=0;x<SCREEN_TILES_H;x++){
			if(x < 19)
				vram[(VRAM_TILES_H*y)+x] = 4;
			else
				vram[(VRAM_TILES_H*y)+x] = 5;
	}
	rtl_RamifyFont(8,titlecharmap,0xD1,0xFF);
	rtl_Print(1,1,	PSTR("ORIGINAL GAME"));
	rtl_Print(2,3,	PSTR("CHARLES DOTY"));
	rtl_Print(1,10,	PSTR("BG GRAPHICS"));
	rtl_Print(2,12,	PSTR("ALEC BOURQUE"));
	rtl_Print(1,19,	PSTR("UZEBOX VERSION"));
	rtl_Print(2,21,	PSTR("LEE WEBER"));
//	rtl_Print(1,24, PSTR("PLAY TESTING"));

}


#define HIGHSCORE_RAMTILES_OFFSET (RAM_TILES_COUNT-2)*64

void RamifyAndSortEEProm(uint8_t score0, uint8_t score1){
	for(uint8_t i=0;i<5;i++)//load all eeprom entries entirely into ram, 5 name byte, and 1 score byte each
		EEPromScore(i,0,(uint8_t *)&ram_tiles[i*6],0);
	
	for(uint8_t i=5;i<7;i++){
		ram_tiles[(i*6)] = i-5;//use a character that can't be in a high score name
		ram_tiles[(i*6)+5] = (i == 5) ? score0 : score1;
	}

	uint8_t keep_sorting = true;
	while(keep_sorting){
		keep_sorting = false;
		for(uint8_t i=6;i>0;i--){
			if(ram_tiles[(i*6)+5] > ram_tiles[((i-1)*6)+5]){
				keep_sorting = true;//we go through the list until it never happens, then it's sorted
				for(uint8_t j=0;j<6;j++){//now swap the entries
					uint8_t previous = ram_tiles[((i-1)*6)+j];
					ram_tiles[((i-1)*6)+j] = ram_tiles[(i*6)+j];//put the higher score up in the list overwriting the old higher position
					ram_tiles[(i*6)+j] = previous;
				}
			}
		}
	}

}

inline bool HighScoreEntry(){//return;
	uint8_t score0 = Frogs[0].Score;
	uint8_t score1 = Frogs[1].Score;
	uint8_t onlineLocalSlot = 0xff;
#if WITH_UZENET
	if(FF_UZENET()){
		onlineLocalSlot = UzeNet_GetLocalSlot();
		/* High scores are local-machine records. Do not insert the remote
		 * player's score under a name they cannot enter on this console. */
		if(onlineLocalSlot == 0) score1 = 0;
		else if(onlineLocalSlot == 1) score0 = 0;
	}
#endif
	GameFlags |= GF_IN_GUI;
	HideSprites();
	WaitVsync(1);
	uint8_t done[2] = {0,0};
	uint8_t boardpos[2] = {255,255,};//place on the scoreboard
	uint8_t scoreplace[2] = {0,0};//which letter position we are on during entry

	for(uint8_t i=0;i<SCREEN_TILES_H;i++)
		vram[(SCOREY*VRAM_TILES_H)+i] = 72+RAM_TILES_COUNT;//blank out top HUD

	WaitVsync(1);

	//sprite are cleared so we can use ram_tiles as a buffer to do our high score sorting. once we know the position of a score
	//this isn't very efficient code but easier this way. this code would need some changes to support more than 2 players

	RamifyAndSortEEProm(score0,score1);

	//player scores are added and the order was updated, now scan back through looking for 0 or 1 to determine board pos
	for(uint8_t i=0;i<5;i++){
		if(ram_tiles[(i*6)] < MAXPLAYERS)
			boardpos[ram_tiles[i*6]] = i;
	}

	if(!FF_TWO_PLAYER() || FF_CHEAT(1))
		boardpos[1] = 255;//bots and cheaters can't enter the list
	if(FF_CHEAT(0))
		boardpos[0] = 255;//cheaters never prosper...I wonder if that's really true?
#if WITH_UZENET
	if(onlineLocalSlot < 2)
		boardpos[onlineLocalSlot ^ 1u] = 255;
#endif

	//now if the boardpos for the player is higher than 0-4 the score didn't make it to the list
	//we know the position to write into eeprom, now we can RamifyFont() and get the names
	rtl_RamifyFont(0,highscorecharmap,0xD0,255);//load up our fontset for name entry

	if((boardpos[0] == 255) && (boardpos[1] == 255))
		return true;

	WaitVsync(1);



	if(boardpos[0] != 255)
		rtl_Print(ENDSCORE1X-9,SCREEN_TILES_V-1,PSTR("NEW RECORD!"));
	else
		done[0] = 1;

	if(boardpos[1] != 255)
		rtl_Print(ENDSCORE1X+4,SCREEN_TILES_V-1,PSTR("NEW RECORD!"));
	else
		done[1] = 1;


OldJoyVal[0] = OldJoyVal[1] = 255;//I don't think this needs to be here anymore, but I'm too lazy to test if thats always true!
	__asm__ __volatile__(".global frog_name_input\nfrog_name_input:" ::: "memory");
	uint8_t flashcounter = 0;
	while(true){
		WaitVsync(1);
		flashcounter++;
		for(uint8_t i=0;i<MAXPLAYERS;i++){
			if(boardpos[i] == 255 || done[i])//no high score or done entering
				continue;

			uint8_t pad = (onlineLocalSlot < 2) ? 0u : i;
if(!OldJoyVal[pad]){
			if((JoyVal[pad] & BTN_LEFT) /*&& !(OldJoyVal[i] & BTN_LEFT)*/ && scoreplace[i]){
				//vram[  (VRAM_TILES_H*16)+5+(i*8)+scoreplace[i]  ] = 72+RAM_TILES_COUNT;//vram[].....overwrite character with blank
				//scorename[(i*5)+scoreplace[i]] = ' ';
				scoreplace[i]--;
				FFTriggerFx(SFX_JUMP2);
			}else if((JoyVal[pad] & BTN_RIGHT) /*&& !(OldJoyVal[pad] & BTN_RIGHT)*/ && scoreplace[i] < 4){
				scoreplace[i]++;
				FFTriggerFx(SFX_JUMP2);
			}else if((JoyVal[pad] & BTN_UP)){// && !(OldJoyVal[pad] & BTN_UP)){
				if(scorename[(i*5)+scoreplace[i]] == ' ')
					scorename[(i*5)+scoreplace[i]] = 'Z';
				else if(--scorename[(i*5)+scoreplace[i]] < 'A')
					scorename[(i*5)+scoreplace[i]] = ' ';
			}else if((JoyVal[pad] & BTN_DOWN) || (FFInput_IsMouse(pad) && (JoyVal[pad] & BTN_B))){// mouse LMB cycles letter
				if(scorename[(i*5)+scoreplace[i]] == ' ')
					scorename[(i*5)+scoreplace[i]] = 'A';
				else if(++scorename[(i*5)+scoreplace[i]] > 'Z')
					scorename[(i*5)+scoreplace[i]] = ' ';
			}
		
			if((JoyVal[pad] & BTN_START)){// && !(JoyVal[pad] & BTN_START))){
				scoreplace[i] = 4;
				JoyVal[pad] = BTN_A|BTN_START;
				OldJoyVal[pad] = BTN_START;
			}
			if(((JoyVal[pad] & BTN_A))){// && !(OldJoyVal[pad] & BTN_A))){
				if(++scoreplace[i]==5){
					scoreplace[i] = 4;
					FFTriggerPCM(SFX_FROG,23,255);
					done[i] = true;
					continue;
				}
			}
}
			for(uint8_t j=0;j<5;j++){
				if(scorename[(i*5)+j] != ' ')
					vram[  (VRAM_TILES_H*(SCREEN_TILES_V-10))+6+j+(i*12)] = 10+(scorename[(i*5)+j]-'A');//+(i*8)+scoreplace[i]
				else
					vram[(VRAM_TILES_H*(SCREEN_TILES_V-10))+6+j+(i*12)] = RAM_TILES_COUNT+72;
			}
			

			if(!done[i] && (flashcounter&3) > 1){
				if(scorename[(i*5)+scoreplace[i]] != ' ')
					vram[  (VRAM_TILES_H*(SCREEN_TILES_V-10))+6+scoreplace[i]+(i*12)] = 72+RAM_TILES_COUNT; 
				else
				vram[  (VRAM_TILES_H*(SCREEN_TILES_V-10))+6+scoreplace[i]+(i*12)] = 12+RAM_TILES_COUNT; 
			}
		}//for(MAXPLAYERS)
//all name data is entered, put it in the correct spot in the buffer

		if(done[0] && done[1]){
			FadeOut(3,true);
			RamifyAndSortEEProm(score0,score1);
			for(uint8_t j=0;j<5;j++){
				if(ram_tiles[(j*6)] < MAXPLAYERS){
					uint8_t pnameoff = ram_tiles[(j*6)]*5;//we stored 0 or 1 for player num in RamifyAndSortEEProm()
					for(uint8_t k=0;k<5;k++)
						ram_tiles[(j*6)+k] = scorename[pnameoff+k];
				}
				EEPromScore(j,1,(uint8_t *)&ram_tiles[j*6],(uint8_t)ram_tiles[(j*6)+5]);
			}
			return true;
		}


		//if(done[0] && done[1])
		//	return true;
	}//while(true)
	return false;
}



/* Two aligned-X, unaligned-Y 16x16 frogs can consume RAM tiles 0..11. */
#define GAMEOVER_FONT_RAM_START 12

//const uint8_t gameover_colors[] PROGMEM = {};
void __attribute__((noinline)) GameOver(){
	GameFlags |= GF_IN_GUI;
	if(FF_DEMO())
		return;
	//uint16_t	Delay	= ENDDELAY;
	WaitVsync(2);
	HideSprites();


	for(uint8_t i=0;i<SCREEN_TILES_H;i++)
		vram[(SCOREY*VRAM_TILES_H)+i] = 72+RAM_TILES_COUNT;//blank out top HUD

//	uint8_t gameover_color_index = 0;
	WaitVsync(1);
	rtl_RamifyFont(GAMEOVER_FONT_RAM_START,gameovercharmap,0xD0,255);
	WaitVsync(1);
	DDRC = 255;//go fullbright since we were doing a night time effect
//Frogs[0].Score=2;

	bool firstWins=Frogs[0].Score > Frogs[1].Score;
	bool secondWins=Frogs[1].Score > Frogs[0].Score;
	DrawSpriteFrame(PLAYER1X,PLAYERY,firstWins?10:19);
	DrawSpriteFrame(PLAYER2X,PLAYERY,secondWins?42:35);
	rtl_Print(firstWins?ENDSCORE1X-6:secondWins?ENDSCORE2X:TIEX,
		SCREEN_TILES_V-1,(firstWins||secondWins)?PSTR("WINNER!"):PSTR("TIE GAME!"));

	DrawNumber(Frogs[0].Score, ENDSCORE1X-(Frogs[0].Score<10)+(Frogs[0].Score>99),SCREEN_TILES_V-9,0);
	DrawNumber(Frogs[1].Score, ENDSCORE2X,SCREEN_TILES_V-9,0);
	__asm__ __volatile__(".global frog_score_shown\nfrog_score_shown:" ::: "memory");
	WaitVsync(256);
	uint8_t titleBlink = Frogs[0].BlinkTime;
	bool enteredScore = HighScoreEntry();
	Frogs[0].BlinkTime = titleBlink;
	if(!enteredScore){//did anyone take the time to enter a score? then don't do the wait loop	
/*		while(1){
			WaitVsync(1);//pads updated in VsyncRoutine

			if(!(--Delay))
				break;
			else{ 
//				rtl_RamifyFontEx(8,titlecharmap,charlist,compfont,0xD0,pgm_read_byte(&gameover_colors[gameover_color_index]));
//				if(++gameover_color_index > 10)
//					gameover_color_index = 0;
			}
		}*/
//	WaitVsync(60);
	WaitVsync(ENDDELAY);
	}
}

#define PAUSEMENUX 10
#define PAUSEMENUY 12
#define PAUSEMENUW 10
#define PAUSEMENUH 8
//const uint8_t FadeAdjustedBG[] PROGMEM = {0xC0,0xC0,0xC0,0xC0,0xC0,0xC0,0};
static __attribute__((noinline)) void PauseMenu(){
	GameFlags |= GF_IN_GUI;
	uint8_t cursorpos = 0;
	uint8_t escapemenu = 0;
	HideSprites();
	WaitVsync(1);
	FFTriggerFx(SFX_PAUSE);
	for(uint8_t y=0;y<=PAUSEMENUH;y++)
		for(uint8_t x=0;x<=PAUSEMENUW;x++)
			ram_tiles[((RAM_TILES_COUNT-2)*64)+(y*(PAUSEMENUW+1))+x] = vram[(VRAM_TILES_H*((PAUSEMENUY)+y))+PAUSEMENUX+x];//save tiles underneath menu
	

	/* PauseMenu is called after this frame's timer decrement.  The final
	 * shade begins on the 13:00 render frame, which leaves 12:59 here. */
	rtl_RamifyFont(0,pausecharmap,0xC0,(TimeSeconds < 13)?0:0xFF);
	RamifyMenuTiles();

	while(true){
		WaitVsync(1);

		for(uint8_t i=0;i<MAXPLAYERS;i++){
			if((JoyVal[i] & BTN_UP) && !(OldJoyVal[i] & BTN_UP)){
				if(--cursorpos > 254)
					cursorpos = 3;
				FFTriggerFx(SFX_TONGUE1);	
			}else if((JoyVal[i] & BTN_DOWN) && !(OldJoyVal[i] & BTN_DOWN)){
				if(++cursorpos > 3)
					cursorpos = 0;
				FFTriggerFx(SFX_TONGUE1);	
			}else if(((JoyVal[i] & BTN_LEFT) && !(OldJoyVal[i] & BTN_LEFT)) || ((JoyVal[i] & BTN_RIGHT) && !(OldJoyVal[i] & BTN_RIGHT))){
				if(cursorpos == 1){//music
					GameFlags ^= GF_MUSIC_ON;
					if(!FF_MUSIC_ON())
						StopSong();
					else
						ResumeSong();
				}else if(cursorpos == 2){//sounds
					GameFlags ^= GF_SOUNDS_ON;
					FFTriggerFx(SFX_TONGUE1);	
				}
			}

			if((JoyVal[i] & (BTN_START|BTN_A|BTN_B)) && !(OldJoyVal[i] & (BTN_START|BTN_A|BTN_B))){
				if(cursorpos == 0){//resume
					escapemenu = true;
				}else if(cursorpos == 3){//quit
					escapemenu = true;
					FF_DEMO_STOP();//break out to main menu the same way demos do.
				}
			}
		}

		if(escapemenu)
			break;
		DrawMenu (PAUSEMENUX+0,PAUSEMENUY+0,PAUSEMENUW,PAUSEMENUH);
		MenuSetTile(PAUSEMENUX,PAUSEMENUY+1+(cursorpos*2),4);
		rtl_Print(PAUSEMENUX+1,PAUSEMENUY+1,PSTR("RESUME"));
		//rtl_Print(PAUSEMENUX+1,PAUSEMENUY+3,PSTR("MUSIC ON"));if(!FF_MUSIC_ON())	{rtl_Print(PAUSEMENUX+7,PAUSEMENUY+3,PSTR("OFF"));}
		if(!FF_MUSIC_ON())	{rtl_Print(PAUSEMENUX+1,PAUSEMENUY+3,PSTR("MUSIC OFF"));}else{rtl_Print(PAUSEMENUX+1,PAUSEMENUY+3,PSTR("MUSIC ON"));}
		if(!FF_SOUNDS_ON())	{rtl_Print(PAUSEMENUX+1,PAUSEMENUY+5,PSTR("SFX   OFF"));}else{rtl_Print(PAUSEMENUX+1,PAUSEMENUY+5,PSTR("SFX   ON"));}
		rtl_Print(PAUSEMENUX+1,PAUSEMENUY+7,PSTR("QUIT"));

	}
	for(uint8_t y=0;y<=PAUSEMENUH;y++)
		for(uint8_t x=0;x<=PAUSEMENUW;x++)
			vram[(VRAM_TILES_H*((PAUSEMENUY)+y))+PAUSEMENUX+x] = ram_tiles[((RAM_TILES_COUNT-2)*64)+(y*(PAUSEMENUW+1))+x];//restore tiles underneath menu
	WaitVsync(1);
	GameFlags &= (uint8_t)~GF_IN_GUI;
}


void SDCrash(){
/*
	while(1){
		WaitVsync(1);
		db();
	}
*/
}
void RamifyFromSD(uint16_t id){
/*
	HideSprites();//important, this takes multiple frame and sprite blitting during SD read will ruin our buffered data
	FRESULT res;

	uint32_t off = id*16;
	uint32_t off2;
	WORD br;
	WORD btr = 16;
	
	pf_lseek(off);
	res = pf_read(ram_tiles,btr,&br);
	if(res)
		SDCrash();

	off = ((ram_tiles[1]<<8)+(ram_tiles[2]));
	off2 = ((ram_tiles[4]<<8)+(ram_tiles[5]));
	pf_lseek(off);
	btr = (RAM_TILES_COUNT)*64;

	if(pf_read((BYTE *)ram_tiles,btr,&br)){
		SDCrash(0);
	}
	if(btr != br){
		SDCrash(0);
	}

	pf_lseek(off2);
	pf_read((BYTE *)vram,(VRAM_TILES_H*SCREEN_TILES_V),&br);
*/
}

