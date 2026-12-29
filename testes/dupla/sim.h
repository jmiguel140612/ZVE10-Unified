/* Substitutos do hardware para testar nucleo/dupla/motor.c no computador (32 bits). */
#include <stdint.h>
#define BARREIRA() __asm__ volatile("" ::: "memory")
#define TRAVAR(x) __sync_bool_compare_and_swap(&(x), 0u, 1u)
#define SOLTAR(x) __sync_lock_release(&(x))
#define VTAB_VALIDA(v) ((v) != 0u)
#define SA_MMIO sim_mmio
#define SA_PROGRAMA_CRC sim_programa_crc
#define RT(tipo, nome) ((tipo)(uintptr_t)sim_##nome)
extern volatile uint32_t sim_mmio[128];
extern uint32_t sim_programa_crc;
extern Impressao impressoes[2];
#define N_IMPRESSOES 2u
unsigned long kallsyms_lookup_name(const char *nome);

int sim_tslp_tsk(uint32_t t);
int sim_wup_tsk(int tid);
int sim_get_tid(int *tid);
int sim_send_msg(uint32_t mbx, uint32_t *msg);
int sim_alloc_msg(uint32_t mbx, uint32_t **msg, uint32_t n, uint32_t o);
uint32_t *sim_get_vph(void);
int sim_dmm_alloc(uint32_t tipo, uint32_t f, uint32_t t, void *saida, uint32_t a);
int sim_dmm_free(uint32_t h, uint32_t f, uint32_t a);
int sim_dmm_open(uint32_t h, uint32_t a, uint32_t b, void *saida, uint32_t c);
int sim_dmm_close(uint32_t h, uint32_t a);
uint32_t sim_jopen(uint32_t modo, void *cb);
uint32_t sim_jclose(uint32_t uid, void *cb);
void sim_jqtab(uint32_t *q);
int sim_resize(void *req, void *cb, uint32_t *seq);
void sim_sa_modo(int c, uint32_t v);
void sim_sa_config(int c, uint32_t v);
void sim_sa_ligar(int c, uint32_t v);
void sim_sa_rodar(int c, uint32_t v);
void sim_sa_base(int c, uint32_t v);
void sim_sa_programa(int c, uint32_t v);
void sim_sa_caixa(int c, uint32_t i, uint32_t v);
uint32_t sim_conv(uint32_t pa, uint32_t a, uint32_t b);
uint32_t sim_jenc(uint32_t uid, void *p);
uint32_t sim_jana(uint32_t uid, void *p);
uint32_t sim_jdec(uint32_t uid, void *p);
