/*
 * temp_alarm - Error-path unit tests (homework skeleton)
 *
 * Task 2: fill in the stubs according to TEST_SPEC.md. Each stub calls
 * ztest_test_skip(), so the binary builds and runs cleanly until the test is
 * implemented.
 *
 * Run:
 *   west twister -T tests/temp_alarm -p native_sim
 */

#include <errno.h>
#include <zephyr/fff.h>
#include <zephyr/ztest.h>

#include "sensor_fake.h"
#include "temp_alarm.h"

#define DEFAULT_THRESHOLD 30

/* Same before() hook as in test_basic.c: a clean fake and an initialised module. */
static void before(void *fixture)
{
	ARG_UNUSED(fixture);

	sensor_fake_reset();
	sensor_fake_init();

	zassume_ok(temp_alarm_init(&fake_sensor_dev, DEFAULT_THRESHOLD),
		   "precondition: temp_alarm_init must succeed");
}

/*
 * ============================================================================
 * Test Suite: temp_alarm_sensor_errors
 *
 * Failures from the sensor driver, injected through the fakes.
 * ============================================================================
 */
ZTEST_SUITE(temp_alarm_sensor_errors, NULL, NULL, before, NULL, NULL);

ZTEST(temp_alarm_sensor_errors, test_fetch_error_propagates)
{
	struct temp_alarm_status status;

	fake_sensor_sample_fetch_fake.return_val = -EIO;

	zassert_equal(temp_alarm_check(), -EIO, "fetch failure must be returned");
	zassert_ok(temp_alarm_get_status(&status), "get_status must succeed");

	zassert_equal(status.last_error, -EIO, "last_error must be -EIO, got %d",
		      status.last_error);
	zassert_equal(fake_sensor_sample_fetch_fake.call_count, 1,
		      "sample_fetch must be called once, got %u",
		      fake_sensor_sample_fetch_fake.call_count);
	zassert_equal(fake_sensor_channel_get_fake.call_count, 0,
		      "channel_get must not run after a fetch failure");
}

ZTEST(temp_alarm_sensor_errors, test_channel_get_error_propagates)
{
	struct temp_alarm_status status;

	fake_sensor_channel_get_fake.custom_fake = NULL;
	fake_sensor_channel_get_fake.return_val = -EIO;

	zassert_equal(temp_alarm_check(), -EIO, "channel_get failure must be returned");
	zassert_ok(temp_alarm_get_status(&status), "get_status must succeed");

	zassert_equal(status.last_error, -EIO, "last_error must be -EIO, got %d",
		      status.last_error);
	zassert_equal(fake_sensor_sample_fetch_fake.call_count, 1,
		      "sample_fetch must be called once, got %u",
		      fake_sensor_sample_fetch_fake.call_count);
	zassert_equal(fake_sensor_channel_get_fake.call_count, 1,
		      "channel_get must be called once, got %u",
		      fake_sensor_channel_get_fake.call_count);
}

ZTEST(temp_alarm_sensor_errors, test_fail_then_recover)
{
	static int fetch_results[] = {-EIO, 0};
	struct temp_alarm_status status;

	SET_RETURN_SEQ(fake_sensor_sample_fetch, fetch_results, ARRAY_SIZE(fetch_results));
	sensor_fake_set_temperature(20);

	zassert_equal(temp_alarm_check(), -EIO, "the first check must return -EIO");
	zassert_ok(temp_alarm_check(), "the second check must succeed");
	zassert_ok(temp_alarm_get_status(&status), "get_status must succeed");

	zassert_equal(status.last_temp, 20, "last_temp must be 20, got %d", status.last_temp);
	zassert_false(status.is_alarming, "20 C must not raise an alarm at a 30 C threshold");
	zassert_equal(status.last_error, -EIO, "last_error must remain -EIO, got %d",
		      status.last_error);
	zassert_equal(fake_sensor_sample_fetch_fake.call_count, 2,
		      "sample_fetch must be called twice, got %u",
		      fake_sensor_sample_fetch_fake.call_count);
	zassert_equal(fake_sensor_channel_get_fake.call_count, 1,
		      "channel_get must run only after the successful fetch");
}

/*
 * ============================================================================
 * Test Suite: temp_alarm_invalid_input
 *
 * Arguments the public API must reject.
 * ============================================================================
 */
ZTEST_SUITE(temp_alarm_invalid_input, NULL, NULL, before, NULL, NULL);

ZTEST(temp_alarm_invalid_input, test_get_status_null)
{
	zassert_equal(temp_alarm_get_status(NULL), -EINVAL,
		      "get_status(NULL) must return -EINVAL");
}

ZTEST(temp_alarm_invalid_input, test_init_without_device)
{
	zassert_equal(temp_alarm_init(NULL, DEFAULT_THRESHOLD), -ENODEV,
		      "init with no device must return -ENODEV");
}

ZTEST(temp_alarm_invalid_input, test_init_threshold_out_of_range)
{
	zassert_equal(temp_alarm_init(&fake_sensor_dev, -1), -EINVAL,
		      "init with a threshold below the minimum must return -EINVAL");
	zassert_equal(temp_alarm_init(&fake_sensor_dev, 101), -EINVAL,
		      "init with a threshold above the maximum must return -EINVAL");
}

ZTEST(temp_alarm_invalid_input, test_set_threshold_out_of_range)
{
	struct temp_alarm_status status;

	zassert_equal(temp_alarm_set_threshold(-1), -EINVAL,
		      "threshold below the minimum must return -EINVAL");
	zassert_equal(temp_alarm_set_threshold(101), -EINVAL,
		      "threshold above the maximum must return -EINVAL");

	sensor_fake_set_temperature(DEFAULT_THRESHOLD + 1);
	zassert_ok(temp_alarm_check(), "check with the original threshold must succeed");
	zassert_ok(temp_alarm_get_status(&status), "get_status must succeed");
	zassert_true(status.is_alarming,
		     "rejected thresholds must leave the default threshold in effect");
}
