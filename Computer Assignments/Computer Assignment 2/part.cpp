#include "main.hpp"

int main(int argc, char *argv []) {
    printf("Log %s\tStarting the process\n", argv[0]);

    int r_pipefd = strtol(argv[1], NULL, 10);
    int w_pipefd = strtol(argv[2], NULL, 10);

    /* read number of stores */
    int num_stores;
    read(r_pipefd, &num_stores, sizeof(num_stores));

    /* read the fifo name */
    char fifo_name[BUFFER_SIZE] = {0};
    read(r_pipefd, fifo_name, BUFFER_SIZE);

    printf("Log %s\tOpening the named pipe\n", argv[0]);
    int fifofd = open(fifo_name, O_RDONLY);
    if (fifofd == -1) {
        perror("Error: open");
        return EXIT_FAILURE;
    }

    printf("Log %s\tReading the named pipe\n", argv[0]);
    Remaining remaining, part_remaining = {0, 0};
    for (int i = 0; i < num_stores; i++) {
        while (!read(fifofd, &remaining, sizeof(remaining))) ;
        part_remaining.price += remaining.price;
        part_remaining.quantity += remaining.quantity;
    }

    write(w_pipefd, &part_remaining, sizeof(part_remaining));

    close(r_pipefd);
    close(w_pipefd);

    printf("Log %s\tCompleting the process\n", argv[0]);
    return EXIT_SUCCESS;
}