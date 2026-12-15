/* Unmodified Frog Feast UZE on CUzeBox AVR/SPI RAM and production UART-v4
 * endpoint, using Bone Shakers' directly provisioned real TLS test fixture.
 * GPL-3.0-or-later. Only host peripherals/provisioning are adapted here. */
#define cu_esp_txl unused_txl
#define cu_esp_process_ipd unused_ipd
#define cu_esp_net_send unused_send
#define cu_esp_update_timer_counts unused_timer
#define cu_esp_service_host_state unused_service
#include "headless_peripherals.h"
#undef cu_esp_txl
#undef cu_esp_process_ipd
#undef cu_esp_net_send
#undef cu_esp_update_timer_counts
#undef cu_esp_service_host_state
#include "cu_spir.h"
#include <openssl/ssl.h>
#include <time.h>
void cu_esp_txl(const char*,auint);
sint32 cu_esp_process_ipd(void);
sint32 cu_esp_net_send(uint32,sint8*,sint32,sint32);
#include "cu_esp_uzenet.c"

static SSL_CTX *tls_ctx;
static SSL *tls;
static int tls_fd;
static unsigned live_steps, replay_steps, restores, checks, ending, finished;
static unsigned title_seen, bad_r1, bad_video, last_confirmed;
static unsigned max_score[2];
static unsigned min_cycles=~0u,max_cycles,min_rows=~0u,max_rows;
static FILE *checkpoints;
static unsigned flow,flow_field,field_now,names,rematched,seeded;
static const char *round_flow;
static unsigned cosmetic_skew,cosmetic_seeded;
static void stage(unsigned next){
    if(next!=flow){flow=next;flow_field=field_now;printf("flow=%u field=%u\n",flow,field_now);fflush(stdout);}
}

void cu_esp_txl(const char *p,auint n){
    if(cu_uzenet_stock_write(p,n))return;
    while(n--){
        unsigned next=(headless_esp.read_buf_pos_in+1)%sizeof headless_esp.read_buf;
        if(next==headless_esp.read_buf_pos_out){fprintf(stderr,"ESP RX overflow\n");exit(4);}
        headless_esp.read_buf[headless_esp.read_buf_pos_in]=*p++;
        headless_esp.read_buf_pos_in=next;
    }
}
sint32 cu_esp_process_ipd(void){
    char b[256];int n=SSL_read(tls,b,sizeof b);
    if(n>0)cu_esp_txl(b,n);
    return n>0?n:0;
}
sint32 cu_esp_net_send(uint32 s,sint8*b,sint32 n,sint32 flags){
    (void)s;(void)flags;int k=SSL_write(tls,b,n);return k>0?k:0;
}
void cu_esp_service_host_state(void){cu_uzenet_tick(cu_avr_getcycle());}
auint cu_esp_update_timer_counts(auint cycle){
    cu_uzenet_tick(cycle);return headless_esp.read_buf_pos_in;
}

static void connect_room(void){
    tls_ctx=SSL_CTX_new(TLS_client_method());
    SSL_CTX_set_verify(tls_ctx,SSL_VERIFY_PEER,0);
    if(SSL_CTX_load_verify_locations(tls_ctx,getenv("FROG_CA"),0)!=1 ||
       SSL_CTX_use_certificate_file(tls_ctx,getenv("FROG_CERT"),SSL_FILETYPE_PEM)!=1 ||
       SSL_CTX_use_PrivateKey_file(tls_ctx,getenv("FROG_KEY"),SSL_FILETYPE_PEM)!=1)exit(4);
    tls_fd=socket(AF_INET,SOCK_STREAM,0);
    struct sockaddr_in a={0};a.sin_family=AF_INET;
    a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=htons(atoi(getenv("FROG_PORT")));
    if(connect(tls_fd,(void*)&a,sizeof a)){perror("Room connect");exit(4);}
    tls=SSL_new(tls_ctx);SSL_set_fd(tls,tls_fd);
    if(SSL_connect(tls)!=1)exit(4);
    fcntl(tls_fd,F_SETFL,O_NONBLOCK);
}

static unsigned word(unsigned a){
    cu_state_cpu_t *c=cu_avr_get_state();return c->sram[a&4095]|((unsigned)c->sram[(a+1)&4095]<<8);
}
static boole observe(auint pc){
    cu_state_cpu_t *c=cu_avr_get_state();
    if(pc==FROG_TITLE_PC)title_seen=1;
    if(pc==FROG_RESTORE_PC)restores++;
    if(pc==FROG_END_PC)ending=1;
    if(pc==FROG_BEGIN_PC && cosmetic_skew && !cosmetic_seeded){
        c->sram[FROG_COSMETIC_ADDR]=cosmetic_skew==1?0x17:0xa7;
        if(cosmetic_skew==2)c->sram[(FROG_GAME_ADDR+62)&4095]&=~0x10u;
        cosmetic_seeded=1;
    }
    if(pc==FROG_BEGIN_PC && round_flow[0] && !seeded){
        c->sram[(FROG_GAME_ADDR+60)&4095]=1;
        c->sram[(FROG_GAME_ADDR+17)&4095]=30;
        c->sram[(FROG_GAME_ADDR+36)&4095]=29;seeded=1;
    }
    if(pc==FROG_SCORE_PC)stage(1);
    if(pc==FROG_NAME_PC){names=1;stage(2);}
    if(pc==FROG_BOARD_PC)stage(3);
    if(pc==FROG_RESUME_PC)stage(4);
    if(pc==FROG_MENU_PC)stage(5);
    if(pc==FROG_STEP_PC){
        if(c->iors[1])bad_r1++;
        if(c->sram[FROG_REPLAY_ADDR]){replay_steps++;return FALSE;}
        live_steps++;
        if(flow==5 && !c->sram[(FROG_GAME_ADDR+63)&4095])rematched=1;
        unsigned frame=word(FROG_NET_ADDR+62);
        for(unsigned i=0;i<2;i++){
            unsigned score=c->sram[(FROG_GAME_ADDR+i*19+17)&4095];
            if(score>max_score[i])max_score[i]=score;
        }
        if(frame>=6 && frame-5>last_confirmed){
            unsigned index=frame-5;
            const uint8 *p=cu_spir_get_state()->ram+(index&7)*64;
            fprintf(checkpoints,"%u ",index);
            for(unsigned j=0;j<64;j++)fprintf(checkpoints,"%02x",j==62?p[j]&0xe0:p[j]);
            fputc('\n',checkpoints);last_confirmed=index;checks++;
        }
    }
    if(ending && c->sram[FROG_NET_ADDR+58]==12)finished=1;
    return FALSE;
}

static int load_uze(const char *path){
    FILE *f=fopen(path,"rb");uint8 h[512];if(!f)return 0;
    if(fread(h,1,512,f)!=512 || memcmp(h,"UZEBOX",6)){fclose(f);return 0;}
    unsigned n=h[8]|((unsigned)h[9]<<8)|((unsigned)h[10]<<16)|((unsigned)h[11]<<24);
    cu_state_cpu_t *c=cu_avr_get_state();memset(c->crom,255,sizeof c->crom);
    int ok=n<=61440 && fread(c->crom,1,n,f)==n;fclose(f);return ok;
}
static void run_frame(unsigned *rows_out,uint32_t *cycles_out){
    unsigned rows=0;uint32_t start=cu_avr_getcycle();
    while(rows<400){auint r=cu_avr_run();if(r&CU_GET_ROW)rows++;if(r&CU_GET_FRAME)break;}
    *rows_out=rows;*cycles_out=(uint32_t)(cu_avr_getcycle()-start);
}

int main(int argc,char **argv){
    if(argc!=4)return 2;
    unsigned peer=atoi(argv[2]),quit_after=atoi(getenv("FROG_QUIT_AFTER"));
    unsigned skew=atoi(getenv("FROG_SKEW")),menu_at=0,last_phase=255;
    unsigned alias_noise=atoi(getenv("FROG_ALIAS_NOISE"));
    round_flow=getenv("FROG_ROUND_FLOW");
    cosmetic_skew=atoi(getenv("FROG_COSMETIC_SKEW"));
    checkpoints=fopen(argv[3],"w");if(!checkpoints)return 2;
    connect_room();if(!load_uze(argv[1]))return 2;
    memset(&headless_esp,0,sizeof headless_esp);
    headless_esp.serial_route=CU_ESP_SERIAL_ESP_MODULE;
    headless_esp.uart_profile=CU_UART_PROFILE_FAST;
    headless_esp.at_firmware_profile=CU_ESP_AT_FW_UZENET;
    headless_esp.emulation_model=1;headless_esp.reset_pin=1;
    headless_esp.baud_rate=115200;
    headless_esp.uart_baud_bits_module=headless_esp.uart_baud_bits_module_default=30;
    headless_esp.user_input_mode=ESP_USER_MODE_UNVARNISHED;
    headless_esp.link_state[0]=CU_ESP_LS_OPEN;
    cu_spir_set_size(2);cu_avr_autofuse(FALSE);cu_ctr_reset();cu_avr_reset();
    headless_esp.reset_pin=1;cu_uzenet_reset();cu_avr_set_execution_hook(observe);
    struct timespec deadline;clock_gettime(CLOCK_MONOTONIC,&deadline);
    unsigned title_fields=0;
    for(unsigned field=0;field<15000;field++){
        field_now=field;
        cu_state_cpu_t *c=cu_avr_get_state();unsigned phase=c->sram[FROG_NET_ADDR+58];
        unsigned frame=word(FROG_NET_ADDR+62),buttons=0;
        if(title_seen && !live_steps && phase==0){
            title_fields++;
            if((title_fields>=70 && title_fields<78)||(title_fields>=90 && title_fields<98))buttons=CU_CTR_SNES_M_DOWN;
            if(title_fields>=110 && title_fields<118)buttons=CU_CTR_SNES_M_START;
        }
        if(live_steps && !ending){
            uint8 g[64];for(unsigned j=0;j<64;j++)g[j]=c->sram[(FROG_GAME_ADDR+j)&4095];
            unsigned slot=c->sram[FROG_NET_ADDR+59];
            unsigned x=g[slot*19],target=slot?166:70,t=(frame+peer*17)%90;
            buttons=(x<target-6?CU_CTR_SNES_M_RIGHT:x>target+6?CU_CTR_SNES_M_LEFT:0) |
                    (t<30?CU_CTR_SNES_M_A:0) | (frame%12<4?CU_CTR_SNES_M_B:0);
            if(alias_noise)buttons=(((frame/3+peer)&1)?CU_CTR_SNES_M_B:CU_CTR_SNES_M_X) |
                                   ((frame/5)&1?CU_CTR_SNES_M_SELECT:0);
            if(quit_after && frame>=quit_after)buttons=peer==0?CU_CTR_SNES_M_START|CU_CTR_SNES_M_SELECT:0;
            if(!quit_after && g[63]>=6){
                if(!menu_at)menu_at=frame;
                buttons=frame-menu_at<20?CU_CTR_SNES_M_DOWN:frame-menu_at>=40?CU_CTR_SNES_M_A:0;
            }
        }
        if(flow && (round_flow[0] || flow<5) && !ending){
            unsigned elapsed=field-flow_field;buttons=0;
            if(flow==2){
                unsigned delay=peer?1100:20;
                if(elapsed>=delay && elapsed<delay+8)buttons=CU_CTR_SNES_M_DOWN;
                if(elapsed>=delay+20 && elapsed<delay+28)buttons=CU_CTR_SNES_M_START;
            }
            if(flow==5){
                if(rematched){if(word(FROG_NET_ADDR+62)>350 && !peer)buttons=CU_CTR_SNES_M_START|CU_CTR_SNES_M_SELECT;}
                else{
                    if(!strcmp(round_flow,"quit") && elapsed<20)buttons=CU_CTR_SNES_M_DOWN;
                    if(elapsed>=50+peer*50 && elapsed<58+peer*50)buttons=CU_CTR_SNES_M_A;
                }
            }
        }
        cu_ctr_setsnes(0,buttons);
        unsigned rows;uint32_t cycles;run_frame(&rows,&cycles);cu_uzenet_tick(cu_avr_getcycle());
        phase=c->sram[FROG_NET_ADDR+58];
        if(phase!=last_phase && (phase<5 || phase>=12)){
            printf("peer=%u field=%u phase=%u frame=%u backend=%u error=%u\n",peer,field,phase,word(FROG_NET_ADDR+62),un_client.state,c->sram[FROG_NET_ADDR+61]);
            fflush(stdout);last_phase=phase;
        }
        if(field>60){
            if(cycles<min_cycles)min_cycles=cycles;if(cycles>max_cycles)max_cycles=cycles;
            if(rows<min_rows)min_rows=rows;if(rows>max_rows)max_rows=rows;
            if(rows!=262 || cycles<475000 || cycles>478000){
                if(bad_video<3)printf("video field=%u rows=%u cycles=%u\n",field,rows,cycles);
                bad_video++;
            }
        }
        if(phase==13){fprintf(stderr,"Network fault: %u\n",c->sram[FROG_NET_ADDR+61]);return 5;}
        if(finished){
            printf("PASS peer=%u slot=%u live=%u replays=%u restores=%u confirmed=%u scores=%u,%u ended=%u bad_r1=%u bad_video=%u cycles=%u..%u rows=%u..%u flow=%u names=%u rematched=%u\n",
                   peer,c->sram[FROG_NET_ADDR+59],live_steps,replay_steps,restores,checks,max_score[0],max_score[1],c->sram[(FROG_GAME_ADDR+63)&4095],bad_r1,bad_video,min_cycles,max_cycles,min_rows,max_rows,flow,names,rematched);
            fflush(stdout);fclose(checkpoints);
            /* Keep the successful peer's real TLS connection alive until the
             * other AVR has consumed its terminal status/END reply. */
            char ready[1024],other[1024];
            snprintf(ready,sizeof ready,"%s/peer-%u.ready",getenv("FROG_OUTPUT"),peer);
            snprintf(other,sizeof other,"%s/peer-%u.ready",getenv("FROG_OUTPUT"),peer^1);
            FILE *marker=fopen(ready,"w");if(!marker)return 7;fclose(marker);
            unsigned waits=0;while(access(other,F_OK) && waits++<10000)usleep(1000);
            if(access(other,F_OK)){fprintf(stderr,"Peer did not complete END\n");return 7;}
            SSL_free(tls);SSL_CTX_free(tls_ctx);close(tls_fd);cu_spir_deinit();
            return !live_steps||!ending||bad_r1||bad_video;
        }
        if(skew && peer==1 && live_steps>50 && field%180==0)usleep(75000);
        deadline.tv_nsec+=16666667;
        if(deadline.tv_nsec>=1000000000){deadline.tv_sec++;deadline.tv_nsec-=1000000000;}
        clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&deadline,0);
    }
    fprintf(stderr,"Online test timed out: live=%u phase=%u\n",live_steps,cu_avr_get_state()->sram[FROG_NET_ADDR+58]);
    return 6;
}
