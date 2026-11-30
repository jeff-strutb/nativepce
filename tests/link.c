/* link.c: stage 0's check that the engine links and its loop runs: a game with
 * nothing in it, run headless for the updates asked (--updates N), each
 * update followed by one draw. Exit 0 when the game saw exactly N updates and
 * N draws, in order; 1 otherwise. No picture or sound exists to check. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "npce/npce.h"

static uint64_t updates, draws, want, out_of_order;

static void update(const npce_input *in)
{
    (void)in;
    if (npce_updates() != updates || draws != updates)
        out_of_order++;
    updates++;
}

static void draw(float between)
{
    (void)between;
    if (draws + 1 != updates)
        out_of_order++;
    draws++;
}

int main(int argc, char **argv)
{
    static const npce_game game = { "link", "npce-link", 60, NULL, update, draw, NULL, 0.0f, 0 };
    int i, r;
    for (i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--updates"))
            want = strtoull(argv[i + 1], NULL, 10);
    r = npce_run(&game, argc, argv);
    printf("link: npce_run %d, %llu updates, %llu draws (asked %llu), %llu out of order\n", r, (unsigned long long)updates,
           (unsigned long long)draws, (unsigned long long)want, (unsigned long long)out_of_order);
    return r == 0 && want && updates == want && draws == want && !out_of_order ? 0 : 1;
}
