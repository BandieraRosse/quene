#include <stdatomic.h>
#include <stdio.h>
#include <unistd.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

// struct timespec {
//     unsigned long st_atime_sec;
//     unsigned long st_atime_nsec;
// };
typedef int clockid_t;
#define SYS_clock_gettime       228
#define CLOCK_REALTIME 0

int __clock_gettime(clockid_t clockid, struct timespec *tp)
{
    return syscall(SYS_clock_gettime, clockid, tp);
}

#define QUENE_SIZE 65536
struct quene{
    int lock;
    int num;//元素个数
    int head;//队头
    int tail;
    int value[QUENE_SIZE];
};

#define THREAD_NUM 16

void init_quene(struct quene *quene)
{
    quene->lock=0;
    quene->num=0;
    quene->head=0;
    quene->tail=0;
    memset(quene, 0, QUENE_SIZE);
}

int in_quene(struct quene *quene, int value)
{
    while(quene->lock==1)
        sched_yield();
    quene->lock=1;

    if(quene->num==QUENE_SIZE)
        return -1;
    quene->value[quene->head] = value;
    quene->num++;
    quene->head++;
    printf("in_quene, quene->head: %d, quene->num: %d\n", quene->head, quene->num);
    if(quene->head==QUENE_SIZE)
        quene->head=0;

    quene->lock=0;
    return 0;
}

int out_quene(struct quene *quene, int *right)
{
    while(quene->lock==1)
        sched_yield();
    quene->lock=1;

    if(quene->num==0)
    {
        *right = -1;
        return 0;
    }
    int ret = quene->value[quene->tail];
    quene->num--;
    quene->tail++;
    if(quene->tail==QUENE_SIZE)
        quene->tail=0;

    quene->lock=0;
    *right = 0;
    return ret;
}

struct quene *quene;
#define TASK_LIMIT 100 //执行次数
int task_limit = 0;

//入队
void* task(void* arg) {
    int thread_id = *(int*)arg;
    // printf("线程 %d 开始执行任务\n", thread_id);
    
    while(task_limit<TASK_LIMIT)
    {
        if(in_quene(quene, 2)==0)
            task_limit++;
    }
    
    // printf("线程 %d 完成任务\n", thread_id);
    return NULL;
}

void* task_out(void* arg) {
    int thread_id = *(int*)arg;
    // printf("线程 %d 开始执行任务\n", thread_id);
    
    int right=0;
    while(task_limit<TASK_LIMIT)
    {
        right=1;
        int ret = out_quene(quene, &right);
        if(right==0)
            task_limit++;
    }
    
    // printf("线程 %d 完成任务\n", thread_id);
    return NULL;
}

int main()
{
    struct timespec tp;
    struct timespec tp1;
    __clock_gettime(CLOCK_REALTIME, &tp);
    printf("开始时间: %lu+%lu微秒\n", tp.tv_sec, tp.tv_nsec/1000);

    /* start */
    // usleep(1000000);
    quene = malloc(sizeof(struct quene));
    init_quene(quene);
    printf("quene init\n");

    //入队
    pthread_t threads[THREAD_NUM];
    int thread_ids[THREAD_NUM];
    //出队
    pthread_t threads_out[THREAD_NUM];
    int thread_ids_out[THREAD_NUM];
    // 创建线程
    for (int i = 0; i < THREAD_NUM; i++) {
        thread_ids[i] = i;
        if (pthread_create(&threads[i], NULL, task, &thread_ids[i]) != 0) {
            printf("创建线程失败");
            exit(0);
            return 1;
        }
        //出队，消费者
        thread_ids_out[i] = THREAD_NUM+i;
        if (pthread_create(&threads_out[i], NULL, task_out, &thread_ids_out[i]) != 0) {
            printf("创建线程失败");
            exit(0);
            return 1;
        }
    }
    //等待所有线程退出
    for (int i = 0; i < THREAD_NUM; i++) {
        pthread_join(threads[i], NULL);
        pthread_join(threads_out[i], NULL);
    }


    // int right;
    // task_limit=0;
    // while(task_limit<100000000)//一亿次，约一秒
    // {
    //     in_quene(quene, 1);
    //     int ret = out_quene(quene, &right);
    //     // printf("返回值: %d\n", ret);
    //     task_limit++;
    // }


    __clock_gettime(CLOCK_REALTIME, &tp1);
    long sec = tp1.tv_sec-tp.tv_sec;
    long nsec;
    if(tp1.tv_nsec < tp.tv_nsec)
    {
        sec--;
        nsec = 1000000000 + tp1.tv_nsec - tp.tv_nsec;
    }
    else
        nsec = tp1.tv_nsec - tp.tv_nsec;
    printf("结束时间: %lu+%lu微秒, 用时: %lu+%lu微秒\n", tp1.tv_sec, tp1.tv_sec/1000, sec, nsec/1000);
    
    return 0;
}