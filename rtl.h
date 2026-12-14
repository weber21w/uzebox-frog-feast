extern uint8_t ram_tiles[];

static uint8_t rtl_FontStartOffset;
static const int8_t *rtl_CharMap;

static inline void rtl_SetVram(uint8_t x, uint8_t y, uint8_t t){
	vram[(y*VRAM_TILES_H)+x] = t;
}

/* FrogFeast only ever searches the currently ramified character map. */
static uint8_t rtl_FindChar(int8_t ch){
	uint8_t pos = 0;
	while(true){
		int8_t t = pgm_read_byte(&rtl_CharMap[pos]);
		if(t == 0 || pos == 255)
			return 255;
		if(t == ch)
			return pos+rtl_FontStartOffset;
		pos++;
	}
}

/* The generated compact font contains every glyph used by the active maps. */
static uint8_t rtl_SearchCharList(int8_t ch){
	uint8_t pos = 0;
	while(true){
		int8_t t = pgm_read_byte(&CharListOpt[pos]);
		if(t == 0 || t == -1)
			return 255;
		if(t == ch)
			return pos;
		pos++;
	}
}

void rtl_RamifyFont(uint8_t tileOffset, const int8_t *cmap, uint8_t backcolor, uint8_t fontcolor){
	WaitVsync(1);
	rtl_FontStartOffset = tileOffset;
	rtl_CharMap = cmap;

	uint16_t rtoff = (uint16_t)tileOffset << 6;
	uint8_t moff = 0;
	uint8_t iteration = 0;

	while(rtoff < (RAM_TILES_COUNT*64)){
		uint8_t c = pgm_read_byte(&cmap[moff++]);
		if(c == 0)
			return;

		uint8_t glyph = rtl_SearchCharList(c);
		if(glyph == 255)
			return;

		uint16_t src = (uint16_t)glyph << 3;
		for(uint8_t row=0; row<8; row++){
			uint8_t bits = pgm_read_byte(&CompFontOpt[src++]);
			for(uint8_t bit=0; bit<8; bit++)
				ram_tiles[rtoff++] = (bits & (0x80 >> bit)) ? fontcolor : backcolor;
		}
		if(++iteration > 1)
			WaitVsync(1);
	}
}

/* Shared character placement removes the duplicated flash/RAM print bodies. */
static uint8_t __attribute__((noinline)) rtl_PutChar(uint8_t x, uint8_t y, int8_t c){
	if(x <= VRAM_TILES_H-1 && c != ' '){
		uint8_t t = rtl_FindChar(c);
		if(t <= RAM_TILES_COUNT)
			rtl_SetVram(x,y,t);
	}
	return x+1;
}

void rtl_Print(uint8_t x, uint8_t y, const char *string){
	while(true){
		int8_t c = pgm_read_byte(string++);
		if(c == 0)
			return;
		x = rtl_PutChar(x,y,c);
	}
}

void rtl_PrintRam(uint8_t x, uint8_t y, char *string){
	while(true){
		int8_t c = *string++;
		if(c == 0)
			return;
		x = rtl_PutChar(x,y,c);
	}
}

inline void rtl_Print1num(uint8_t x, uint8_t y, uint8_t val){
	vram[(y*VRAM_TILES_H)+x] = 12+val;
}

void rtl_Print2num(uint8_t x, uint8_t y, uint16_t val){
	if(val > 99)
		val = 99;
	rtl_Print1num(x--,y,(val%10));
	rtl_Print1num(x,y,(val/10));
}

void rtl_Print3num(uint8_t x, uint8_t y, uint16_t val){
	if(val > 999)
		val = 999;
	rtl_Print1num(x--,y,(val%10));
	rtl_Print1num(x--,y,(val%100)/10);
	rtl_Print1num(x,y,(val/100));
}

void rtl_Print4num(int x,int y, unsigned long val){
	for(uint8_t i=0;i<4;i++){
		uint8_t c=val%10;
		rtl_Print1num(x--,y,(val>0 || i==0)?c:0);
		val=val/10;
	}
}
