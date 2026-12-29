/* Prints the module's chain_params (or, with any argument, its ui_hierarchy)
 * for tests/check_metadata.py. */
#include <stdio.h>
#include "moonivibe_meta.h"

int main(int argc, char **argv)
{
    (void)argv;
    fputs(argc > 1 ? MOONIVIBE_UI_HIERARCHY : MOONIVIBE_CHAIN_PARAMS, stdout);
    return 0;
}
