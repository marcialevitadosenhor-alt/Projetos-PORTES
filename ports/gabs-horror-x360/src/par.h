// Divide o trabalho de tela cheia em faixas, uma por thread de hardware livre.
#include <pthread.h>
#include <semaphore.h>
#include <stdint.h>
#include "xsdk/thread.h"

#define PAR_WORKERS 3
// multiplos de 32 linhas: as faixas nao dividem blocos da textura "tiled"
static const int par_edge[PAR_WORKERS + 2] = { 0, 192, 384, 544, 720 };
static struct { sem_t go[PAR_WORKERS], done; pthread_t thread[PAR_WORKERS]; void (*fn)(int, int, void *); void *arg; int count; } par;

static void *par_worker(void *index)
{
	static const int hardware[PAR_WORKERS] = { 3, 5, 1 }; // 2 e o audio, 4 e o controle
	const int i = (int)(intptr_t)index;
	xsdk_thread_move(hardware[i]);
	for (;;) {
		sem_wait(&par.go[i]);
		if (!par.fn) return 0;
		par.fn(par_edge[i + 1], par_edge[i + 2], par.arg);
		sem_post(&par.done);
	}
}
static void par_start(void)
{
	sem_init(&par.done, 0, 0);
	for (int i = 0; i < PAR_WORKERS; i++) {
		sem_init(&par.go[i], 0, 0);
		if (pthread_create(&par.thread[i], 0, par_worker, (void *)(intptr_t)i)) break;
		par.count++;
	}
}
static void par_rows(void (*fn)(int, int, void *), void *arg)
{
	if (par.count < PAR_WORKERS) { fn(0, 720, arg); return; }
	par.fn = fn;
	par.arg = arg;
	for (int i = 0; i < PAR_WORKERS; i++) sem_post(&par.go[i]);
	fn(par_edge[0], par_edge[1], arg);
	for (int i = 0; i < PAR_WORKERS; i++) sem_wait(&par.done);
}
static void par_stop(void)
{
	par.fn = 0;
	for (int i = 0; i < par.count; i++) { sem_post(&par.go[i]); pthread_join(par.thread[i], 0); }
	par.count = 0;
}
