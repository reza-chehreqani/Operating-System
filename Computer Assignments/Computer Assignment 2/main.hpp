#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <math.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>

#include <string>
#include <vector>
#include <algorithm>

#define READ_END 0
#define WRITE_END 1

#define BUFFER_SIZE 1024

struct Remaining {
    int price;
    int quantity;
};