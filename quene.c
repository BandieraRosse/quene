#include <stdatomic.h>
#include <stdio.h>
#include <unistd.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/syscall.h>
#include <time.h>


#define CLOCK_REALTIME 0

int __clock_gettime(clockid_t clockid, struct timespec *tp) {
    return syscall(SYS_clock_gettime, clockid, tp);
}

#define QUEUE_SIZE 65536  // 修正拼写错误

// 使用pthread自旋锁或互斥锁
typedef struct {
    pthread_spinlock_t spinlock;  // 或使用 pthread_mutex_t
    _Atomic int num;              // 原子计数器
    int head;
    int tail;
    int value[QUEUE_SIZE];
} Queue;

#define THREAD_NUM 128
#define TASK_LIMIT 1000000  // 增加测试次数

// 全局原子计数器
_Atomic int task_limit = 0;
_Atomic int produced = 0;
_Atomic int consumed = 0;

void init_queue(Queue *queue) {
    pthread_spin_init(&queue->spinlock, PTHREAD_PROCESS_PRIVATE);
    atomic_store(&queue->num, 0);
    queue->head = 0;
    queue->tail = 0;
    memset(queue->value, 0, sizeof(queue->value));
}

void destroy_queue(Queue *queue) {
    pthread_spin_destroy(&queue->spinlock);
}

// 使用自旋锁的入队操作
int enqueue(Queue *queue, int value) {
    pthread_spin_lock(&queue->spinlock);
    
    int num = atomic_load(&queue->num);
    if (num == QUEUE_SIZE) {
        pthread_spin_unlock(&queue->spinlock);
        return -1;  // 队列满
    }
    
    queue->value[queue->head] = value;
    queue->head = (queue->head + 1) % QUEUE_SIZE;
    atomic_fetch_add(&queue->num, 1);
    
    pthread_spin_unlock(&queue->spinlock);
    return 0;
}

// 使用自旋锁的出队操作
int dequeue(Queue *queue, int *success) {
    pthread_spin_lock(&queue->spinlock);
    
    int num = atomic_load(&queue->num);
    if (num == 0) {
        pthread_spin_unlock(&queue->spinlock);
        *success = 0;
        return 0;
    }
    
    int ret = queue->value[queue->tail];
    queue->tail = (queue->tail + 1) % QUEUE_SIZE;
    atomic_fetch_sub(&queue->num, 1);
    
    pthread_spin_unlock(&queue->spinlock);
    *success = 1;
    return ret;
}

// 生产者线程。 生产然后消费
void* producer_task(void* arg) {
    Queue* queue = (Queue*)arg;
    int success;
    
    while (atomic_load(&produced) < TASK_LIMIT) {
        if (enqueue(queue, 2) == 0) {
            atomic_fetch_add(&produced, 1);
        }
        // 可以添加usleep(1)来减少CPU占用
        int val = dequeue(queue, &success);
        if (success) {
            atomic_fetch_add(&consumed, 1);
        }
    }
    
    return NULL;
}

// 消费者线程
void* consumer_task(void* arg) {
    Queue* queue = (Queue*)arg;
    int success;
    
    while (atomic_load(&consumed) < TASK_LIMIT) {
        int val = dequeue(queue, &success);
        if (success) {
            atomic_fetch_add(&consumed, 1);
        }
    }
    
    return NULL;
}

int main() {
    struct timespec tp, tp1;
    __clock_gettime(CLOCK_REALTIME, &tp);
    printf("开始时间: %ld秒 %ld纳秒\n", tp.tv_sec, tp.tv_nsec);

    // 初始化队列
    Queue *queue = malloc(sizeof(Queue));
    init_queue(queue);
    printf("队列初始化完成\n");

    // 创建线程
    pthread_t producers[THREAD_NUM];
    pthread_t consumers[THREAD_NUM];
    
    // 创建生产者线程
    for (int i = 0; i < THREAD_NUM; i++) {
        if (pthread_create(&producers[i], NULL, producer_task, queue) != 0) {
            perror("创建生产者线程失败");
            exit(EXIT_FAILURE);
        }
    }
    
    // 创建消费者线程
    // for (int i = 0; i < THREAD_NUM; i++) {
    //     if (pthread_create(&consumers[i], NULL, consumer_task, queue) != 0) {
    //         perror("创建消费者线程失败");
    //         exit(EXIT_FAILURE);
    //     }
    // }
    
    // 等待所有线程完成
    for (int i = 0; i < THREAD_NUM; i++) {
        pthread_join(producers[i], NULL);
        // pthread_join(consumers[i], NULL);
    }
    
    // 验证结果
    printf("生产数量: %d\n", atomic_load(&produced));
    printf("消费数量: %d\n", atomic_load(&consumed));
    printf("队列剩余元素: %d\n", atomic_load(&queue->num));
    
    __clock_gettime(CLOCK_REALTIME, &tp1);
    long sec = tp1.tv_sec - tp.tv_sec;
    long nsec = tp1.tv_nsec - tp.tv_nsec;
    
    if (nsec < 0) {
        sec--;
        nsec += 1000000000L;
    }
    
    printf("结束时间: %ld秒 %ld纳秒\n", tp1.tv_sec, tp1.tv_nsec);
    printf("总用时: %ld秒 %ld微秒\n", sec, nsec/1000);
    
    // 清理资源
    destroy_queue(queue);
    free(queue);
    
    return 0;
}