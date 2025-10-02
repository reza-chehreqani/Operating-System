#include "main.hpp"

const char *PARTS_FILENAME = "Parts.csv";

int main(int argc, char *argv []) {
    /* get stores path */
    if (argc < 2) {
        fprintf(stderr, "Error: Invalid Input\n");
        return EXIT_FAILURE;
    }
    std::string stores_path = argv[1];
    if (stores_path.back() != '/')
        stores_path += '/';

    printf("Log %s\topening parts file\n", argv[0]);
    std::string parts_file_path = stores_path + PARTS_FILENAME;
    FILE *parts_file = fopen(parts_file_path.c_str(), "r");
    if (parts_file == NULL) {
        perror("Error: fopen");
        return EXIT_FAILURE;
    }

    printf("Log %s\treading parts file\n", argv[0]);
    char *parts_line = NULL;
    size_t len = 0;
    getline(&parts_line, &len, parts_file);
    
    std::vector<std::string> parts_name;
    char *part_name = strtok(parts_line, ",");
    while (part_name) {
        parts_name.push_back(part_name);
        part_name = strtok(NULL, ",");
    }

    free(parts_line);
    fclose(parts_file);

    printf("Available parts:\n");
    for (int i = 0; i < parts_name.size(); i++)
        printf("%d. %s\n", i + 1, parts_name[i].c_str());

    printf("Enter the indices of the parts you want to select (separated by spaces): ");

    char buffer[BUFFER_SIZE];
    std::vector<std::string> seleceted_parts;
    fgets(buffer, sizeof(buffer), stdin);

    char *token = strtok(buffer, " ");
    while (token) {
        int index = strtol(token, NULL, 10);
        seleceted_parts.push_back(parts_name[index - 1]);
        token = strtok(NULL, " ");
    }

    printf("Log %s\tcreating named pipes (FIFO)\n", argv[0]);
    for (const auto& part_name : seleceted_parts)
        if (mkfifo(part_name.c_str(), 0666) == -1) {
            perror("Error: mkfifo");
            return EXIT_FAILURE;
        }

    printf("Log %s\treading directory\n", argv[0]);
    DIR *dir = opendir(stores_path.c_str());
    if (dir == NULL) {
        perror("Error: opendir");
        return EXIT_FAILURE;
    }

    std::vector<std::string> stores_file_name, stores_name;
    struct dirent *entry;
    struct stat info; 
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || 
            strcmp(entry->d_name, "..") == 0 ||
            strcmp(entry->d_name, PARTS_FILENAME) == 0
        )
            continue;

        std::string store_path = stores_path + entry->d_name;
        if (stat(store_path.c_str(), &info) == -1) {
            perror("Error: stat");
            continue;
        }

        if (S_ISDIR(info.st_mode)) {
            continue;
        }


        stores_file_name.push_back(entry->d_name);

        /* remove file extension */
        char *dot = strrchr(entry->d_name, '.');
        if (dot != NULL) {
            *dot = '\0';
        }
        stores_name.push_back(entry->d_name);
    }
    closedir(dir);

    int num_stores = stores_name.size();
    pid_t stores_pid[num_stores];
    int stores_r_pipefd[num_stores][2], stores_w_pipefd[num_stores][2]; /* read and write pipes*/

    for (int i = 0; i < num_stores; i++) {
        printf("Log %s\tcreating %s process\n", argv[0], stores_name[i].c_str());

        /* create the pipes */
        if (pipe(stores_w_pipefd[i]) == -1 || pipe(stores_r_pipefd[i]) == -1) {
            fprintf(stderr,"Error: pipe failed\n");
            return EXIT_FAILURE;
        }

        /* fork a child process */
        stores_pid[i] = fork();

        if (stores_pid[i] < 0) { /* error occurred */
            perror("Error: fork failed");
            return EXIT_FAILURE;
        } else if (stores_pid[i] == 0) { /* child process */
            /* close unused end of the pipes */
            close(stores_r_pipefd[i][READ_END]);
            close(stores_w_pipefd[i][WRITE_END]);

            /* convert file descriptor of the pipes to strings */
            char str_r_fd[3], str_w_fd[3];
            snprintf(str_r_fd, sizeof(str_r_fd), "%d", stores_w_pipefd[i][READ_END]);
            snprintf(str_w_fd, sizeof(str_w_fd), "%d", stores_r_pipefd[i][WRITE_END]);
            /* execute store program */
            execlp("./store", stores_name[i].c_str(), str_r_fd, str_w_fd, NULL);
            
            perror("Error: execlp failed");
            return EXIT_FAILURE;
        } else { /* parent process */
            /* close unused end of the pipes */
            close(stores_r_pipefd[i][WRITE_END]);
            close(stores_w_pipefd[i][READ_END]);

            std::string buffer;
            buffer += stores_path + stores_file_name[i]; /* add the store file path */
            for (const auto& part_name : seleceted_parts) /* add seperators and parts' named pipe */
                buffer += ',' + part_name;

            write(stores_w_pipefd[i][WRITE_END], buffer.c_str(), buffer.length());
        }
    }

    /* create parts' process */
    int num_selected_parts = seleceted_parts.size();
    pid_t parts_pid[num_selected_parts];
    int parts_r_pipefd[num_selected_parts][2], parts_w_pipefd[num_selected_parts][2];

    for (int i = 0; i < num_selected_parts; i++) {
        printf("Log %s\tcreating %s process\n", argv[0], seleceted_parts[i].c_str());

        /* create the pipes */
        if (pipe(parts_r_pipefd[i]) == -1 || pipe(parts_w_pipefd[i]) == -1) {
            fprintf(stderr,"Error: pipe failed\n");
            return EXIT_FAILURE;
        }

        /* fork a child process */
        parts_pid[i] = fork();

        if (parts_pid[i] < 0) { /* error occurred */
            perror("Error: fork failed");
            return EXIT_FAILURE;
        } else if (parts_pid[i] == 0) { /* child process */
            /* close unused end of the pipes */
            close(parts_r_pipefd[i][READ_END]);
            close(parts_w_pipefd[i][WRITE_END]);

            /* convert file descriptor of the pipes to strings */
            char str_r_fd[3], str_w_fd[3];
            snprintf(str_r_fd, sizeof(str_r_fd), "%d", parts_w_pipefd[i][READ_END]);
            snprintf(str_w_fd, sizeof(str_w_fd), "%d", parts_r_pipefd[i][WRITE_END]);

            /* execute part program */
            execlp("./part", seleceted_parts[i].c_str(), str_r_fd, str_w_fd, NULL);
            
            perror("Error: execlp failed");
            return EXIT_FAILURE;
        } else { /* parent process */
            /* close unused end of the pipes */
            close(parts_r_pipefd[i][WRITE_END]);
            close(parts_w_pipefd[i][READ_END]);

            /* write number of stores */
            write(parts_w_pipefd[i][WRITE_END], &num_stores, sizeof(num_stores));

            /* write the name of the part's named pipe*/
            write(parts_w_pipefd[i][WRITE_END], seleceted_parts[i].c_str(), seleceted_parts[i].length());
        }
    }

    std::vector<Remaining> parts_remaining(num_selected_parts, {0, 0});
    for (int i = 0; i < num_selected_parts; i++) {
        printf("Log %s\treading the remainig of %s\n", argv[0], seleceted_parts[i].c_str());

        /* read the part price and quantity*/
        read(parts_r_pipefd[i][READ_END], &parts_remaining[i], sizeof(parts_remaining[i]));

        /* parent will wait for the child to complete */
        waitpid(parts_pid[i], NULL, 0);

        /* close the read end of the pipe */
        close(parts_r_pipefd[i][READ_END]);
        close(parts_w_pipefd[i][WRITE_END]);

        /* remove the part's named pipe (FIFO) */
        if (remove(seleceted_parts[i].c_str()) != 0) {
            perror("Error: remove");
            return EXIT_FAILURE;
        }
    }

    int total_profit = 0;
    for (int i = 0; i < num_stores; i++) {
        printf("Log %s\treading the profit of %s store\n", argv[0], stores_name[i].c_str());

        /* read the store profit */
        int store_profit;
        read(stores_r_pipefd[i][READ_END], &store_profit, sizeof(store_profit));
        total_profit += store_profit;

        /* parent will wait for the child to complete */
        waitpid(stores_pid[i], NULL, 0);

        /* close the read and write ends of the pipe */
        close(stores_r_pipefd[i][READ_END]);
        close(stores_w_pipefd[i][WRITE_END]);
    }

    printf("\n");
    for (int i = 0; i < num_selected_parts; i++)
        printf("%s\n\tprice: %d\tquantity: %d\n",
            seleceted_parts[i].c_str(),
            parts_remaining[i].price,
            parts_remaining[i].quantity
        );
    
    printf("\nTotal Profit: %d\n", total_profit);
    
    return EXIT_SUCCESS;
}