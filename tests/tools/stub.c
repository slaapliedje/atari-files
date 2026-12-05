/* Stand-in for a viewer program in tests: reports its arguments through
   Hatari's NatFeats and exits. */
#include <gem.h>
#include <string.h>

__asm__(".text\n.even\nnf_id_:\n\t.dc.w 0x7300\n\trts\nnf_call_:\n\t.dc.w 0x7301\n\trts\n");
extern long nf_id(const char *) __asm__("nf_id_");
extern long nf_call(long id, const char *) __asm__("nf_call_");

int main(int argc, char **argv)
{
    char line[300] = "T: STUB ran with:";
    long id = nf_id("NF_STDERR");
    int i;
    appl_init();
    for (i = 1; i < argc; i++) { strcat(line, " "); strncat(line, argv[i], 200); }
    strcat(line, "\n");
    if (id) nf_call(id, line);
    appl_exit();
    return 0;
}
