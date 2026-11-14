/* Compile as C and link against the actual C++ task implementation. */
#include "sensors/gnss/gnss_task.h"
#include "sensors/gnss/gnss_record.h"

#include <assert.h>
#include <stddef.h>

void test_gnss_c_api(void)
{
    gnss_status_t status = {0};
    assert(!gnss_start_task(NULL));
    gnss_get_status(&status);
    gnss_get_status(NULL);
    assert(status.parsed_records == 0U);
}
