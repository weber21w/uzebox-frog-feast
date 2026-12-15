#!/usr/bin/env python3
"""Exercise the actual C RNG and fly routines, compiled with host kernel stubs."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def function(source, name):
    start = re.search(r'inline void ' + name + r'\(\)\s*\{', source).start()
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


def main():
    defines = (ROOT/'vendor/kernel/defines.h').read_text().split('#elif JOYSTICK == TYPE_NES')[0]
    buttons = dict(re.findall(r'#define\s+(BTN_\w+)\s+(\d+)', defines))
    source = (ROOT/'FRGFEAST.c').read_text()
    harness = '''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define inline
#define PROGMEM
#define RAM_TILES_COUNT 39
#define WITH_UZENET 1
#define pgm_read_byte(p) (*(const uint8_t*)(p))
#define TriggerFx(...) ((void)0)
#define TriggerNote(...) ((void)0)
#pragma pack(push,1)
'''
    harness += ''.join(f'#define {key} {value}\n' for key, value in buttons.items())
    harness += '#include "FFDefines.h"\n#pragma pack(pop)\n'
    harness += function(source, 'CheckFlies') + '\n' + function(source, 'UpdateFlies')
    harness += '''
static uint16_t reference(uint16_t state){
    unsigned bit=(state^(state>>2)^(state>>3)^(state>>5))&1;
    return (state>>1)|(bit<<15);
}
int main(void){
    for(unsigned seed=0;seed<65536;seed++){
        prng_state=seed;
        assert(prng()==reference(seed));
    }
    prng_state=0xdead;
    uint8_t seen[256]={0};
    for(unsigned i=0;i<255;i++){
        uint8_t next=CosmeticRandom();
        assert(next && !seen[next]);seen[next]=1;
        assert(prng_state==0xdead);
    }
    assert(CosmeticRandom()==0xeb); /* first value after the period */

    /* Two timelines: one repeatedly loses a fly; the other does not.
     * Different cosmetic histories and sound settings must not affect ANY
     * other fly, its respawn side, fly-count schedule, or gameplay RNG. */
    for(unsigned caught=0;caught<4;caught++){
        memset(&game,0,sizeof game);prng_state=0xdead;
        for(unsigned i=0;i<4;i++){
            Flies[i].x=40+i*40;Flies[i].y=60;
            Flies[i].RebirthTimer=FLY_ALIVE_RIGHT;
        }
        FrogState a=game,b=game;
        for(unsigned tick=0;tick<10000;tick++){
            game=a;UpdateFlies();a=game;
            game=b;GameFlags^=GF_SOUNDS_ON;
            for(unsigned j=0;j<tick%7;j++)CosmeticRandom();
            if(!(tick%37))Flies[caught].RebirthTimer=159;
            UpdateFlies();b=game;
            assert(a.rng==b.rng);
            assert((a.flags&GF_FLY4)==(b.flags&GF_FLY4));
            for(unsigned i=0;i<4;i++)if(i!=caught)
                assert(!memcmp(&a.flies[i],&b.flies[i],sizeof(Fly)));
        }
    }
    /* Catching consumes no random draw, still awards the normal chain score,
     * and changes only the fly actually intersecting the tongue. */
    memset(&game,0,sizeof game);prng_state=0x1234;
    Frogs[0].State=TONGUEING|FACING;Frogs[0].x=40;Frogs[0].y=60;
    Frogs[0].TongueTime=8;
    for(unsigned i=0;i<4;i++){
        Flies[i].x=i?120+i*20:58;Flies[i].y=60;
        Flies[i].RebirthTimer=FLY_ALIVE_LEFT;
    }
    CheckFlies();assert(prng_state==0x1234);
    assert(Frogs[0].Score==2 && Frogs[0].Chain==1);
    assert(!FF_FLY_ALIVE(0));
    for(unsigned i=1;i<4;i++)assert(FF_FLY_ALIVE(i));
    puts("PASS: actual C RNG equivalence, cosmetic period/independence, 40000 isolated fly ticks, catch scoring");
}
'''
    with tempfile.TemporaryDirectory(prefix='frog-randomness-') as folder:
        path = Path(folder)
        (path/'test.c').write_text(harness)
        subprocess.run([os.environ.get('HOST_CC','cc'), '-std=c99', '-O2',
                        '-I'+str(ROOT), str(path/'test.c'), '-o', str(path/'test')], check=True)
        subprocess.run([str(path/'test')], check=True)


if __name__ == '__main__':
    main()
