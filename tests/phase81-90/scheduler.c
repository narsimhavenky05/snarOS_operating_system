/* Exercise real job transitions without executing privileged instructions. */
#include "platform64.h"
#include <assert.h>
#define irq64_save() 0ULL
#define irq64_restore(flags) ((void)(flags))
#include "../../arch/x86_64/platform/task64.c"
int main(void)
{
    current=0;
    assert(!task64_job_control(0,3)&&!task64_job_control(1,3));
    assert(!task64_job_control(TASK64_MAX,3));
    tasks[2].state=TASK64_READY;
    assert(!task64_job_control(2,3));
    tasks[2].user.root=4096;
    assert(!task64_job_control(2,1));
    outputs90[2].active=1;
    assert(task64_job_control(2,1)&&tasks[2].state==TASK64_STOPPED);
    assert(!task64_job_control(2,0)&&!task64_job_control(2,1));
    assert(task64_job_control(2,4)&&tasks[2].state==TASK64_READY);
    assert(task64_job_control(2,1)&&task64_job_control(2,2));
    current=2;assert(task64_job_active()&&!task64_job_control(2,3));
    for(unsigned i=0;i<1050;i++)task64_job_putchar('a');
    assert(outputs90[2].used==1024&&outputs90[2].overflow);
    current=0;
    assert(task64_job_control(2,3)&&tasks[2].state==TASK64_DONE);
    assert(tasks[2].result.value==137&&!task64_job_control(2,2));
    assert(task64_job_control(2,0)&&task64_job_control(2,4));
    return 0;
}
