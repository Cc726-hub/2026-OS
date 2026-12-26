#include "console.h"
#include "proc.h"

#define INPUT_CAPACITY 256

static struct {
    struct spinlock lock;
    uint64 read, committed, edit;
    char data[INPUT_CAPACITY];
} input;

void
console_init(void)
{
    initlock(&input.lock, "console input");
}

void
console_input(int c)
{
    acquire(&input.lock);
    if (c == '\b' || c == 127 || c == ('U' - '@')) {
        while (input.edit != input.committed) {
            input.edit--;
            console_output("\b \b", 3, false);
            if (c != ('U' - '@'))
                break;
        }
    } else if (c && input.edit - input.read < INPUT_CAPACITY) {
        char byte = c == '\r' ? '\n' : c;
        input.data[input.edit++ % INPUT_CAPACITY] = byte;
        console_output(&byte, 1, false);
        if (byte == '\n' || input.edit - input.read == INPUT_CAPACITY) {
            input.committed = input.edit;
            proc_wakeup(&input.read);
        }
    }
    release(&input.lock);
}

long
console_read(uint32 len, uint64 dst, bool user)
{
    pgtbl_t root = user ? myproc()->pgtbl : 0;
    uint32 done = 0;
    acquire(&input.lock);
    while (done < len) {
        while (input.read == input.committed) {
            if (done)
                goto out;
            proc_sleep(&input.read, &input.lock);
        }
        char byte = input.data[input.read % INPUT_CAPACITY];
        if (user) {
            if (uvm_copyout(root, dst + done, &byte, 1))
                break;
        } else {
            *(char *)(dst + done) = byte;
        }
        input.read++;
        done++;
        if (byte == '\n')
            break;
    }
out:
    release(&input.lock);
    return done;
}
