//Made on Oct 28. 2026 5:34 PM
//also with these dates i mean "when i created this file" not when i last updated it
#include "audio.h"
#include <stdint.h>
#include <unistd.h>
#include "delay.h"

extern int printf(const char* format, ...);
extern uint8_t inb(uint16_t port);
extern void outb(uint16_t port, uint8_t val);
extern uint16_t inw(uint16_t port);
extern void outw(uint16_t port, uint16_t val);
extern uint32_t inl(uint16_t port);
extern void outl(uint16_t port, uint32_t val);

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

#define AC97_VENDOR_ID   0x8086
#define AC97_DEVICE_ID   0x2415
#define AC97_SAMPLE_RATE 48000
#define AC97_BUF_SAMPLES 2048

typedef struct __attribute__((packed)){
    uint32_t addr;
    uint16_t len;
    uint16_t flags;
} ac97_bdl_t;

static int g_ac97_ready=0;
static uint16_t g_ac97_mixer=0;
static uint16_t g_ac97_bm=0;
static int16_t g_ac97_buf[AC97_BUF_SAMPLES * 2] __attribute__((aligned(4096)));
static ac97_bdl_t g_ac97_bdl __attribute__((aligned(16)));

static uint32_t pci_make_addr(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset){
    uint32_t addr=0x80000000;
    addr=addr+((uint32_t)bus << 16);
    addr=addr+((uint32_t)slot << 11);
    addr=addr+((uint32_t)func << 8);
    addr=addr+(uint32_t)(offset & 0xFC);
    return addr;
}

static uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset){
    uint32_t addr=pci_make_addr(bus, slot, func, offset);
    outl(PCI_CONFIG_ADDR, addr);
    return inl(PCI_CONFIG_DATA);
}

static void pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val){
    uint32_t addr=pci_make_addr(bus, slot, func, offset);
    outl(PCI_CONFIG_ADDR, addr);
    outl(PCI_CONFIG_DATA, val);
}

static int ac97_find(void){
    for(int bus=0;bus<256;bus++){
        for(int slot=0;slot<32;slot++){
            uint32_t id=pci_read32((uint8_t)bus, (uint8_t)slot, 0, 0x00);
            uint16_t vendor=(uint16_t)(id & 0xFFFF);
            uint16_t device=(uint16_t)((id >> 16) & 0xFFFF);

            if(vendor==0xFFFF){
                continue;
            }

            if(vendor==AC97_VENDOR_ID && device==AC97_DEVICE_ID){
                uint32_t bar0=pci_read32((uint8_t)bus, (uint8_t)slot, 0, 0x10);
                uint32_t bar1=pci_read32((uint8_t)bus, (uint8_t)slot, 0, 0x14);
                if((bar0 & 1)==0 || (bar1 & 1)==0){
                    continue;
                }
                g_ac97_mixer=(uint16_t)(bar0 & 0xFFFC);
                g_ac97_bm=(uint16_t)(bar1 & 0xFFFC);

                uint32_t cmd=pci_read32((uint8_t)bus, (uint8_t)slot, 0, 0x04);
                cmd=cmd | 0x05;
                pci_write32((uint8_t)bus, (uint8_t)slot, 0, 0x04, cmd);
                return 1;
            }
        }
    }
    return 0;
}

static void ac97_mix_write(uint8_t reg, uint16_t val){
    outw((uint16_t)(g_ac97_mixer + reg), val);
}

static uint16_t ac97_mix_read(uint8_t reg){
    return inw((uint16_t)(g_ac97_mixer + reg));
}

static uint32_t ac97_bm_read(uint8_t reg){
    return inl((uint16_t)(g_ac97_bm + reg));
}

static void ac97_bm_write(uint8_t reg, uint32_t val){
    outl((uint16_t)(g_ac97_bm + reg), val);
}

static void ac97_bm_write16(uint8_t reg, uint16_t val){
    outw((uint16_t)(g_ac97_bm + reg), val);
}

static void ac97_bm_write8(uint8_t reg, uint8_t val){
    outb((uint16_t)(g_ac97_bm + reg), val);
}

static void ac97_reset(void){
    ac97_mix_write(0x00, 0x0000);
    for(int i=0;i<100000;i++){
        if((ac97_mix_read(0x00) & 0x0001)==0){
            break;
        }
    }
    ac97_mix_write(0x02, 0x0000);
    ac97_mix_write(0x18, 0x0000);
}

static void ac97_bm_reset(void){
    ac97_bm_write8(0x1B, 0x02);
    for(int i=0;i<100000;i++){
        if((ac97_bm_read(0x1B) & 0x02)==0){
            break;
        }
    }
}

static void ac97_tone(uint32_t frequency){
    if(frequency==0){
        return;
    }

    uint32_t half_period=AC97_SAMPLE_RATE / (2 * frequency);
    if(half_period==0){
        half_period=1;
    }

    for(uint32_t i=0;i<AC97_BUF_SAMPLES;i++){
        uint32_t phase=(i / half_period) & 1;
        if(phase){
            g_ac97_buf[i*2]=20000;
            g_ac97_buf[i*2+1]=20000;
        }
        else{
            g_ac97_buf[i*2]=-20000;
            g_ac97_buf[i*2+1]=-20000;
        }
    }

    g_ac97_bdl.addr=(uint32_t)(uintptr_t)g_ac97_buf;
    g_ac97_bdl.len=AC97_BUF_SAMPLES;
    g_ac97_bdl.flags=0x0000;

    ac97_bm_reset();
    ac97_bm_write16(0x16, 0xFFFF);
    ac97_bm_write(0x10, (uint32_t)(uintptr_t)&g_ac97_bdl);
    ac97_bm_write8(0x15, 0x00);
    ac97_bm_write8(0x1B, 0x01);

    for(int i=0;i<10000000;i++){
        uint16_t picb=(uint16_t)(ac97_bm_read(0x18) & 0xFFFF);
        if(picb==0){
            break;
        }
    }

    ac97_bm_write8(0x1B, 0x00);
}

static void play_sound(uint32_t frequency){
    if(frequency==0) return;

    if(g_ac97_ready){
        ac97_tone(frequency);
        return;
    }

    uint32_t div;
    uint8_t tmp;

    div=1193180 / frequency;
    outb(0x43, 0xB6);
    outb(0x42, (uint8_t)(div));
    outb(0x42, (uint8_t)(div >> 8));

    tmp=inb(0x61);
    if(tmp != (tmp | 3)){
        outb(0x61, tmp | 3);
    }
}

//You know one day someone is going to find this source code and think:
//Damn, What was going on in this guys head while making these comments???
//To that i say: lAlllaALlalaLLAllaLAlalaLlLALAAAAA
//this is my house, its my fucking home. Its my home

//God dammit ive been trying to fix this for so long
void play_beep(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }

    printf("ac97_ready=%u mixer=0x%X bm=0x%X\n",
           (unsigned)g_ac97_ready, (unsigned)g_ac97_mixer, (unsigned)g_ac97_bm);

    printf("Playing beep 1..\n");
    play_sound(440);
    delay(1);
    printf("Playing beep 2..\n");
    play_sound(840);
    delay(1);
    printf("Playing beep 3..\n");
    play_sound(140); //A4 o algo
    delay(1);
    nosound();
    
    printf("Beep complete!\n");
}

//Notes for musical keyboard
void play_g(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(240);
    delay(1);
    nosound(); 
}

void play_f(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(340);
    delay(1);
    nosound(); 
}

void play_e(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(440);
    delay(1);
    nosound(); 
}

void play_d(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(540);
    delay(1);
    nosound(); 
}

void play_c(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(640);
    delay(1);
    nosound(); 
}

void play_b(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(740);
    delay(1);
    nosound(); 
}

void play_a(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(840);
    delay(1);
    nosound(); 
}


//short

void play_g_short(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(240);
    delay(1);
    nosound(); 
}

void play_f_short(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(340);
    delay(1);
    nosound(); 
}

void play_e_short(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(440);
    delay(1);
    nosound(); 
}

void play_d_short(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(540);
    delay(1);
    nosound(); 
}

void play_c_short(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(640);
    delay(1);
    nosound(); 
}

void play_b_short(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(740);
    delay(1);
    nosound(); 
}

void play_a_short(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(840);
    delay(1);
    nosound(); 
}


//medium

void play_g_medium(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(240);
    delay(2);
    nosound(); 
}

void play_f_medium(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(340);
    delay(2);
    nosound(); 
}

void play_e_medium(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(440);
    delay(2);
    nosound(); 
}

void play_d_medium(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(540);
    delay(2);
    nosound(); 
}

void play_c_medium(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(640);
    delay(2);
    nosound(); 
}

void play_b_medium(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(740);
    delay(2);
    nosound(); 
}

void play_a_medium(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(840);
    delay(2);
    nosound(); 
}


//long

void play_g_long(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(240);
    delay(4);
    nosound(); 
}

void play_f_long(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(340);
    delay(4);
    nosound(); 
}

void play_e_long(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(440);
    delay(4);
    nosound(); 
}

void play_d_long(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(540);
    delay(4);
    nosound(); 
}

void play_c_long(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(640);
    delay(4);
    nosound(); 
}

void play_b_long(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(740);
    delay(4);
    nosound(); 
}

void play_a_long(void){
    if(!g_ac97_ready){
        if(ac97_find()){
            ac97_reset();
            ac97_bm_reset();
            g_ac97_ready=1;
        }
    }
    play_sound(840);
    delay(4);
    nosound(); 
}