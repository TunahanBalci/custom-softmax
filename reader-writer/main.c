#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <time.h>

#define MAX_REALS 10
#define OP_COUNT 5

// shared vars
int BUFFER = 0;
int password_table[MAX_REALS];
int password_used[MAX_REALS] = {0};
int read_count = 0;

// locks
sem_t wrt_sem;
pthread_mutex_t read_count_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t password_mutex   = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t print_mutex      = PTHREAD_MUTEX_INITIALIZER;

// thread info
typedef struct {
    int thread_no;
    int is_real;   // 1 real 0 dummy
} thread_info_t;

// check password
int verify_password(int pwd) {
    for (int i = 0; i < MAX_REALS; i++) {
        if (password_table[i] == pwd) {
            return 1; 
        }
    }
    return 0; 
}

// give password
int acquire_password() {
    for (int i = 0; i < MAX_REALS; i++) {
        if (!password_used[i]) {
            password_used[i] = 1;
            return password_table[i];
        }
    }
    return -1;
}

// make fake password
int generate_dummy_password() {
    int pwd, unique;
    do {
        pwd = 100000 + rand() % 900000; // 6 digits
        unique = 1;
        for (int i = 0; i < MAX_REALS; i++) {
            if (password_table[i] == pwd) {
                unique = 0;
                break;
            }
        }
    } while (!unique);
    return pwd;
}

// reader task
void* reader_thread(void* arg) {
    thread_info_t* info = (thread_info_t*)arg;
    int my_password;

    pthread_mutex_lock(&password_mutex);
    if (info->is_real) {
        my_password = acquire_password();
    } else {
        my_password = generate_dummy_password();
    }
    pthread_mutex_unlock(&password_mutex);

    for (int i = 0; i < OP_COUNT; i++) {
        sleep(1); // wait 1 sec

        // check password
        pthread_mutex_lock(&password_mutex);
        int is_valid = verify_password(my_password);
        pthread_mutex_unlock(&password_mutex);

        if (is_valid && info->is_real) {
            // reader lock
            pthread_mutex_lock(&read_count_mutex);
            read_count++;
            if (read_count == 1) {
                sem_wait(&wrt_sem);
            }
            pthread_mutex_unlock(&read_count_mutex);

            // read buffer
            int value = BUFFER;

            // print safe
            pthread_mutex_lock(&print_mutex);
            printf("| %-9d | %-21s | %-20s | %-18d |\n", info->thread_no, "real", "reader", value);
            pthread_mutex_unlock(&print_mutex);

            pthread_mutex_lock(&read_count_mutex);
            read_count--;
            if (read_count == 0) {
                sem_post(&wrt_sem);
            }
            pthread_mutex_unlock(&read_count_mutex);
        } else {
            // print deny
            pthread_mutex_lock(&print_mutex);
            printf("| %-9d | %-21s | %-20s | %-18s |\n", info->thread_no, "dummy", "reader", "N/A (Access Denied)");
            pthread_mutex_unlock(&print_mutex);
        }
    }
    free(info);
    pthread_exit(NULL);
}
// writer task
void* writer_thread(void* arg) {
    thread_info_t* info = (thread_info_t*)arg;
    int my_password;

    pthread_mutex_lock(&password_mutex);
    if (info->is_real) {
        my_password = acquire_password();
    } else {
        my_password = generate_dummy_password();
    }
    pthread_mutex_unlock(&password_mutex);

    for (int i = 0; i < OP_COUNT; i++) {
        sleep(1); // wait 1 sec

        // check password
        pthread_mutex_lock(&password_mutex);
        int is_valid = verify_password(my_password);
        pthread_mutex_unlock(&password_mutex);

        if (is_valid && info->is_real) {
            // writer lock
            sem_wait(&wrt_sem);

            // write buffer
            BUFFER = rand() % 10000;

            // print safe
            pthread_mutex_lock(&print_mutex);
            printf("| %-9d | %-21s | %-20s | %-18d |\n", info->thread_no, "real", "writer", BUFFER);
            pthread_mutex_unlock(&print_mutex);

            sem_post(&wrt_sem);
        } else {
            // print deny
            pthread_mutex_lock(&print_mutex);
            printf("| %-9d | %-21s | %-20s | %-18s |\n", info->thread_no, "dummy", "writer", "N/A (Access Denied)");
            pthread_mutex_unlock(&print_mutex);
        }
    }
    free(info);
    pthread_exit(NULL);
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        printf("Usage: %s <num_readers> <num_writers>\n", argv[0]);
        return 1;
    }

    int num_readers = atoi(argv[1]);
    int num_writers = atoi(argv[2]);

    if (num_readers < 1 || num_readers > 9 || num_writers < 1 || num_writers > 9) {
        printf("ERR: Reader and writer thread counts must be between 1 and 9\n");
        return 1;
    }
    if ((num_readers + num_writers) > MAX_REALS) {
        printf("ERR: Total number of real readers and writers cannot exceed 10\n");
        return 1;
    }

    srand(time(NULL));

    // fill passwords
    for (int i = 0; i < MAX_REALS; i++) {
        int pwd, unique;
        do {
            pwd = 100000 + rand() % 900000;
            unique = 1;
            for (int j = 0; j < i; j++) {
                if (password_table[j] == pwd) {
                    unique = 0;
                    break;
                }
            }
        } while (!unique);
        password_table[i] = pwd;
    }

    // init sem
    sem_init(&wrt_sem, 0, 1);

    int total_threads = 2 * (num_readers + num_writers);
    pthread_t* threads = malloc(sizeof(pthread_t) * total_threads);
    int t_idx = 0;

    // print header
    printf("| Thread No | Validity (real/dummy) | Role (reader/writer) | Value read/written |\n");
    printf("| :--- | :--- | :--- | :--- |\n");

    // run real readers
    for (int i = 0; i < num_readers; i++) {
        thread_info_t* info = malloc(sizeof(thread_info_t));
        info->thread_no = t_idx + 1;
        info->is_real = 1;
        pthread_create(&threads[t_idx++], NULL, reader_thread, info);
    }

    // run dummy readers
    for (int i = 0; i < num_readers; i++) {
        thread_info_t* info = malloc(sizeof(thread_info_t));
        info->thread_no = t_idx + 1;
        info->is_real = 0;
        pthread_create(&threads[t_idx++], NULL, reader_thread, info);
    }

    // run real writers
    for (int i = 0; i < num_writers; i++) {
        thread_info_t* info = malloc(sizeof(thread_info_t));
        info->thread_no = t_idx + 1;
        info->is_real = 1;
        pthread_create(&threads[t_idx++], NULL, writer_thread, info);
    }

    // run dummy writers
    for (int i = 0; i < num_writers; i++) {
        thread_info_t* info = malloc(sizeof(thread_info_t));
        info->thread_no = t_idx + 1;
        info->is_real = 0;
        pthread_create(&threads[t_idx++], NULL, writer_thread, info);
    }

    // wait threads
    for (int i = 0; i < t_idx; i++) {
        pthread_join(threads[i], NULL);
    }

    // free locks
    sem_destroy(&wrt_sem);
    pthread_mutex_destroy(&read_count_mutex);
    pthread_mutex_destroy(&password_mutex);
    pthread_mutex_destroy(&print_mutex);
    free(threads);

    return 0;
}