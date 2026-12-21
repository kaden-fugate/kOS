#include "syscall.h"

int main() {
    static const char message[] = "Hello, world! From C user program.\n";
    sys_write(message, sizeof(message) - 1);
    return 0;
}