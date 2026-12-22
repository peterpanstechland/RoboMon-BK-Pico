#pragma once
/* All timings count 20 ms ADC frames. */
typedef struct { unsigned age,run; } Gate;
static inline int interrupt_voice(Gate *g,int speech,unsigned level,unsigned threshold)
{
    if (g->age<8) { g->age++; return 0; }
    g->run=speech && level>=threshold ? g->run+1 : 0;
    return g->run>=4;
}
