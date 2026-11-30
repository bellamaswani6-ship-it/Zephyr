#include<zephyr/kernel.h>
#include<zephyr/sys/printk.h>
#define STACK_SIZE 1024
#define PRIORITY 6
K_THREAD_STACK_DEFINE(thread_stack, STACK_SIZE);
struct k_thread thread_2;
void thread1(void*a,void*b,void*c)
{
int i;
for(i=0;i<3;i++)
{
  printk("in thread1\n");
    k_msleep(5); 
}
}
void thread2(void*a,void*b,void*c)
{
int i;
for(i=0;i<3;i++)
{ 
 printk("in thread2\n");
 k_msleep(10);
}
}
K_THREAD_DEFINE(thread1_id,STACK_SIZE,thread1,NULL,NULL,NULL,PRIORITY,0,0);
int main()
{
k_tid_t thread2_id=k_thread_create(&thread_2,thread_stack,STACK_SIZE,thread2,NULL,NULL,NULL,PRIORITY,0,K_NO_WAIT);
printk("main started\n");
 k_thread_join(thread1_id, K_FOREVER);
k_thread_join(thread2_id, K_FOREVER);
 printk("both threads are completed \n");
}


