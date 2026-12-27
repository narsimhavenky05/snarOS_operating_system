#include "task64.h"
#include "platform64.h"
void sem64_wait(struct sem64 *s)
{
    uint64_t f=irq64_save();
    while(!s->count)task64_block(s);
    s->count--;irq64_restore(f);
}
int sem64_signal(struct sem64 *s)
{
    uint64_t f=irq64_save();
    if(s->count==UINT32_MAX){irq64_restore(f);return 0;}
    s->count++;task64_wake(s);irq64_restore(f);return 1;
}
int mutex64_lock(struct mutex64 *m)
{
    uint64_t f=irq64_save();unsigned id=task64_current()+1;
    if(m->owner==id){irq64_restore(f);return 0;}
    while(m->owner)task64_block(m);
    m->owner=id;irq64_restore(f);return 1;
}
int mutex64_unlock(struct mutex64 *m)
{
    uint64_t f=irq64_save();
    if(m->owner!=task64_current()+1){irq64_restore(f);return 0;}
    m->owner=0;task64_wake(m);irq64_restore(f);return 1;
}
