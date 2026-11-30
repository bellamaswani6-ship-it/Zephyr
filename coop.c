#include<zephyr/kernel.h>
#include<zephyr/sys/printk.h>
#define STACK_SIZE 1024
#define PRIORITY -1
void thread1 (void*a,void*b,void*c)
{
while(1)
{
printk("in thread1 \n");
printk("thread1 is busy waiting \n");
k_busy_wait(5000);
printk("thread1 is going to sleep \n");
k_msleep(200);
printk("thread1 is out of sleep \n");
}
}
void thread2 (void*a,void*b,void*c)
{
while(1)
{
printk("in thread2 \n");
printk("thread2 is busy waiting \n");
k_busy_wait(5000);
printk("thread2 is going to sleep \n");
k_msleep(200);
printk("thread2 is out of sleep \n");
}
}
K_THREAD_DEFINE(thread1_id,STACK_SIZE,thread1,NULL,NULL,NULL,PRIORITY,0,0);
K_THREAD_DEFINE(thread2_id,STACK_SIZE,thread2,NULL,NULL,NULL,PRIORITY,0,0);
int main()
{
printk("Started from main() \n");
while(1)
{
k_msleep(100);
}
}

