void SetSprite(uint8_t x, uint8_t y, uint8_t frame, uint8_t flags){
	if(spritecount >= MAX_SPRITES)
		return;
	sprites[spritecount].x = x;
	sprites[spritecount].y = y;
	sprites[spritecount].tileIndex = frame;
	sprites[spritecount++].flags = flags;
}

void DrawSpriteFrame(uint8_t x, uint8_t y, uint8_t frame){
	if(x >= 232)
		return;

	uint8_t storedFrame;
	uint8_t mirrored = 0;
	uint8_t flags = 0;
	if(frame < 64){
		uint8_t local = frame & 15;
		mirrored = (frame >> 4) & 1;
		/* Local frames 9 and 11 are unreachable; omit their descriptors. */
		storedFrame = local - (local > 9) - (local > 11);
		if(frame & 32)
			storedFrame += 14;
		if(local >= 14)
			flags = SPRITE_FLIP_X | SPRITE_FLIP_Y;
		if(mirrored)
			flags ^= SPRITE_FLIP_X;
	}else if(frame < 72){
		/* Tongue frames 68..71 mirror 64..67. */
		mirrored = (frame >> 2) & 1;
		storedFrame = 28 + (frame & 3);
		if(mirrored)
			flags = SPRITE_FLIP_X;
	}else{
		storedFrame = 32 + (frame - 72);
	}

	uint16_t base = (uint16_t)storedFrame << 2;
	for(uint8_t part=0; part<4; part++){
		uint8_t sourcePart = part ^ mirrored;
		uint8_t tile = pgm_read_byte(&FrameTilesOpt[base + sourcePart]);
		if(tile == 255)
			continue;
		if(spritecount >= MAX_SPRITES)
			return;
		uint8_t partFlags = flags;
		if(tile & FRAME_TILE_FLIP_X){
			tile &= (uint8_t)~FRAME_TILE_FLIP_X;
			partFlags ^= SPRITE_FLIP_X;
		}
		sprites[spritecount].x = x + ((part & 1) << 3);
		sprites[spritecount].y = y + ((part >> 1) << 3);
		sprites[spritecount].tileIndex = tile;
		sprites[spritecount++].flags = partFlags;
	}
}

void FFPrint(uint8_t x,uint8_t y,const uint8_t *string){
	uint8_t i=0;
	uint8_t c;

	while(1){
		c=pgm_read_byte(&(string[i++]));		
		if(c==255)
			break;
		else if(c==254)
			x++;
		else
			SetTile(x++,y,c+201);
	}
}

void HideSprites(){
	spritecount = 0;
	for(uint8_t i=0;i<MAX_SPRITES;i++)
		sprites[i].x = SCREEN_TILES_H*TILE_WIDTH;
}

#define FIRSTNUMTILE 189
#define BLANKNUMTILE 72
void DrawNumber(uint8_t val, uint8_t x, uint8_t y, bool zeropad){
	unsigned char c,i;
	for(i=0;i<3;i++){
		c=val%10;
		if(val>0 || i==0){
			SetTile(x--,y,c+FIRSTNUMTILE);
		}else if(i==1 && zeropad){//only needed for seconds display on timer
			SetTile(x--,y,FIRSTNUMTILE);
		}
		val=val/10;
	}
}

void DrawString(char *String, uint16_t Palette, uint16_t x, uint16_t y){
  // Draw string
}


inline void DrawScores(){
	DrawNumber(Frogs[0].Score,SCORE1X,SCOREY,0);
	DrawNumber(Frogs[1].Score,SCORE2X,SCOREY,0);
	uint8_t seconds = TimeSeconds;
	uint8_t minutes = 0;
	if(seconds >= 60){
		seconds -= 60;
		minutes = 1;
	}
	DrawNumber(minutes, TIMEX+0, TIMEY,0);
	DrawNumber(seconds, TIMEX+3, TIMEY,1);
//DrawNumber(ColorIndex, 10,10,0);
//DrawNumber(pgm_read_byte(&CustomFadeTable[0]),10,10,0);
//DrawNumber(pgm_read_byte(&CustomFadeTable[1]),10,11,0);
//DrawNumber(pgm_read_byte(&CustomFadeTable[2]),10,12,0);
//DrawNumber(pgm_read_byte(&CustomFadeTable[3]),10,13,0);
//DrawNumber(pgm_read_byte(&CustomFadeTable[4]),10,14,0);
//DrawNumber(pgm_read_byte(&CustomFadeTable[5]),10,15,0);
//DrawNumber(pgm_read_byte(&CustomFadeTable[6]),10,16,0);
//DrawNumber(pgm_read_byte(&CustomFadeTable[7]),10,17,0);
//DrawNumber(pgm_read_byte(&CustomFadeTable[8]),10,18,0);
}


void Render(){
	DrawScores();
	HideSprites();
	for(uint8_t i=0;i<MAXPLAYERS;i++){
		if(Frogs[i].InvincibleTimer & 2)
			continue;
		uint8_t rframe = i*32;
		uint8_t facing = (Frogs[i].State & FACING) != 0;
		if(facing)
			rframe += 16;

			if(Frogs[i].State & TONGUEING){//FF_CHEAT(0) = 1;
				uint8_t tongueOffset = 15 + (FF_CHEAT(i) ? 24 : 0);
				uint8_t xoff = facing ? Frogs[i].x+tongueOffset : Frogs[i].x-tongueOffset;
				DrawSpriteFrame(xoff,Frogs[i].y-0,pgm_read_byte(&TongueFrames[Frogs[i].TongueTime])+(facing*4));
			

			if(FF_CHEAT(i)){
				uint8_t sx = facing ? Frogs[i].x+15 : Frogs[i].x-7;
				int8_t step = facing ? 8 : -8;
				for(uint8_t j=0;j<3;j++){
					SetSprite(sx,Frogs[i].y,SPRITE_TILE_CHEAT,0);
					sx += step;
				}
			}
			}
		if(Frogs[i].State & SWIMMING){//draw water ripples
			if((!i && (FF_TIME_SUB() & 2)) || (i && !(FF_TIME_SUB() & 2)))//don't draw full ripples on both frogs in the same frame(crashes sometimes/run out of time)
				DrawSpriteFrame(Frogs[i].x-6 +(Frogs[i].x&2),Frogs[i].y,72+((Frogs[i].x&4)>>2));
			else
				DrawSpriteFrame(Frogs[i].x+14-(Frogs[i].x&2),Frogs[i].y,74+((Frogs[i].x&4)>>2));
			
		}
		
		if(Frogs[i].BlinkTime < 4 && (Frogs[i].State & (SITTING|SWIMMING)))
			rframe += 3;
		if(TimeSeconds < 24 || (TimeSeconds == 24 && !FF_TIME_SUB()))//swap light and dark frog banks
			rframe ^= 32;
	//	Frogs[i].State = STUNNED;
//	Frogs[i].Facing = 0;
		rframe += Frogs[i].Frame;
		DrawSpriteFrame(Frogs[i].x,Frogs[i].y,rframe);
	/*	if(Frogs[i].Facing)
			rframe += 6;
		if(Frogs[i].State & (HOPPING|LEAPING|JUMPING))
			rframe++;
		DrawSpriteFrame(Frogs[i].x,Frogs[i].y,rframe);
	*/
		
	}
	for(uint8_t i=0;i<MAXFLIES;i++){
		if(!FF_FLY_ACTIVE(i) || !FF_FLY_ALIVE(i))
			continue;
		uint8_t flyAlt = (prng_state >> i) & 1; /* Drawing never advances simulation. */
		SetSprite(Flies[i].x,Flies[i].y+(flyAlt*4),FLYSPRITE,flyAlt ? SPRITE_FLIP_Y : 0);
	}
}
