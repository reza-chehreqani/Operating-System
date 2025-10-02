#include "main.hpp"

struct Transaction {
    float price;
    int quantity;
};

struct Part {
    std::string name;
    std::vector<Transaction> remainings;
};

enum Operation {
    INPUT,
    OUTPUT
};

int main(int argc, char *argv []) {
    printf("Log %s\tStarting the process\n", argv[0]);

    int r_pipefd = strtol(argv[1], NULL, 10);
    int w_pipefd = strtol(argv[2], NULL, 10);

    /* read the store file path and parts' named pipe */
    char buffer[BUFFER_SIZE] = {0};
    read(r_pipefd, buffer, BUFFER_SIZE);

    char *token = strtok(buffer, ",");
    char *store_file_path = token;

    std::vector<std::string> parts_name;
    token = strtok(NULL, ",");
    while (token) {
        parts_name.push_back(token);
        token = strtok(NULL, ",");
    }

    printf("Log %s\tOpening %s\n", argv[0], store_file_path);
    FILE *store_file = fopen(store_file_path, "r");
    if (store_file == NULL) {
        perror("Error: fopen");
        return EXIT_FAILURE;
    }

    char *line = NULL;
    size_t len = 0;
    std::vector<Part> parts;
    int store_profit = 0;

    printf("Log %s\tReading %s\n", argv[0], store_file_path);
    while (getline(&line, &len, store_file) != -1) {
        std::string name = strtok(line, " ,\n\r");
        float price = strtof(strtok(NULL, " ,\n\r"), NULL);
        int quantity = strtol(strtok(NULL, " ,\n\r"), NULL, 10);
        Operation operation = strcmp(strtok(NULL, " ,\n\r"), "input") == 0 ? INPUT : OUTPUT;

        if (find(parts_name.begin(), parts_name.end(), name) != parts_name.end()) {
            auto part = std::find_if(parts.begin(), parts.end(), [&name](const Part& part) {
                return part.name == name;
            });

            if (part == parts.end()) { /* add a new part */
                switch (operation) {
                case INPUT:
                    parts.push_back(Part {
                        name,
                        { Transaction {price, quantity} }
                    });
                    break;

                case OUTPUT:
                    fprintf(stderr, "Error: Empty Store\n");
                    return EXIT_FAILURE;
                }
            } else { /* an existing part */
                switch (operation) {
                case INPUT:
                    part->remainings.push_back(Transaction {price, quantity});
                    break;
                
                case OUTPUT:
                    while (quantity > 0)
                    {
                        auto& first_transaction = part->remainings[0];
                        if (quantity < first_transaction.quantity) {
                            store_profit += round(quantity * (price - first_transaction.price));
                            first_transaction.quantity -= quantity;
                            quantity = 0;
                        } else {
                            store_profit += round(first_transaction.quantity * (price - first_transaction.price));
                            quantity -= first_transaction.quantity;
                            part->remainings.erase(part->remainings.begin());
                        }
                    }
                    break;
                }
            }
        }
    }

    free(line);
    fclose(store_file);

    write(w_pipefd, &store_profit, sizeof(store_profit));

    for (const auto& part_name : parts_name) {
        printf("Log %s\tWriting the remaining of %s\n", argv[0], part_name.c_str());
        int part_fifofd = open(part_name.c_str(), O_WRONLY);
        if (part_fifofd == -1) {
            perror("Error: open");
            exit(EXIT_FAILURE);
        }

        auto part = std::find_if(parts.begin(), parts.end(), [&part_name](const Part& part) {
            return part.name == part_name;
        });

        Remaining remaining = {0, 0};
        for (auto& transaction : part->remainings) {
            remaining.quantity += transaction.quantity;
            remaining.price += transaction.price * transaction.quantity;
        }

        write(part_fifofd, &remaining, sizeof(remaining));

        close(part_fifofd);
    }

    close(r_pipefd);
    close(w_pipefd);
    
    printf("Log %s\tCompleting the process\n", argv[0]);
    return EXIT_SUCCESS;
}