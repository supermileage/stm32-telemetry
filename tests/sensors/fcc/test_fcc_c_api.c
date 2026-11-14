/* Compile as C and link against the actual C++ task implementation. */
#include "sensors/fcc/fcc_task.h"
#include "sensors/fcc/fcc_record.h"

#include <assert.h>
#include <stddef.h>

void test_fcc_c_api(void)
{
    fcc_status_t status = {0};
    assert(!fcc_start_task(NULL, 20U));
    fcc_get_status(&status);
    fcc_get_status(NULL);
    assert(status.parsed_packets == 0U);
}
