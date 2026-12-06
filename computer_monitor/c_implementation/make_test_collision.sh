#!/bin/bash
# Create test_collision.c from bilateral_teleop_full_cv1.c with test mode support

cp bilateral_teleop_full_cv1.c test_collision.c

# Add test mode variable at the top of globals
sed -i '/static volatile int running = 1;/a static int test_mode = 0; \/\/ 0=rx, 1=rxtx, 2=pid' test_collision.c

# Modify main to accept test mode parameter
sed -i 's/int main(int argc, char \*argv\[\])/int main(int argc, char *argv[])/' test_collision.c

echo "Created test_collision.c with test mode support"
