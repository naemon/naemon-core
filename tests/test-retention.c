#include <check.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "naemon/objects_service.h"
#include "naemon/objects_command.h"
#include "naemon/objects_host.h"
#include "naemon/downtime.h"
#include "naemon/events.h"
#include "naemon/xrddefault.c"

#define TARGET_SERVICE_NAME "my_service"
#define TARGET_HOST_NAME "my_host"

static host *hst;
static command *cmd;
static service *svc;

/* This is separate due to it being required from inside the tests. */
void setup_objects(void)
{

	init_objects_command(1);
	cmd = create_command("my_command", "/bin/true");
	ck_assert(cmd != NULL);
	register_command(cmd);

	init_objects_host(1);
	hst = create_host(TARGET_HOST_NAME);
	ck_assert(hst != NULL);
	hst->check_command_ptr = cmd;
	hst->retain_status_information = TRUE;
	register_host(hst);

	init_objects_service(1);
	svc = create_service(hst, TARGET_SERVICE_NAME);
	ck_assert(svc != NULL);
	svc->check_command_ptr = cmd;
	svc->retain_status_information = TRUE;
	register_service(svc);

}

void teardown_objects(void)
{

	destroy_objects_command();
	destroy_objects_host();
	destroy_objects_service(TRUE);

}

void setup(void)
{

	init_event_queue();
	setup_objects();

	retain_state_information = TRUE;
	retention_file = nm_strdup("/tmp/retention.dat");
	temp_file = nm_strdup("/tmp/retention.tmp");

	initialize_retention_data();

}

void teardown(void)
{

	teardown_objects();
	cleanup_retention_data();
	destroy_event_queue();

}

START_TEST(retention_data_for_hosts_long_output)
{

	char *long_output = g_strescape("This is a long \n plugin output \n of some sort \n and such \n", "");

	hst->long_plugin_output = strdup(long_output);

	ck_assert(OK == save_state_information(0)); /* this parameter does nothing ... */

	teardown_objects();
	setup_objects();

	ck_assert(OK == read_initial_state_information());
	ck_assert_str_eq(hst->long_plugin_output, long_output);

	g_free(long_output);

}
END_TEST

START_TEST(retention_data_for_services_long_output)
{

	char *long_output = g_strescape("This is a long \n plugin output \n of some sort \n and such \n", "");

	svc->long_plugin_output = strdup(long_output);

	ck_assert(OK == save_state_information(0));

	teardown_objects();
	setup_objects();

	ck_assert(OK == read_initial_state_information());
	ck_assert_str_eq(svc->long_plugin_output, long_output);

	g_free(long_output);

}
END_TEST

/* the host current_attempt must survive a retention round-trip as the integer
   the service path already restores, not collapsed to a boolean */
START_TEST(retention_data_for_hosts_current_attempt)
{

	hst->has_been_checked = TRUE;
	hst->current_state = STATE_DOWN;
	hst->state_type = SOFT_STATE;
	hst->current_attempt = 3;

	ck_assert(OK == save_state_information(0));

	teardown_objects();
	setup_objects();

	ck_assert(OK == read_initial_state_information());
	ck_assert_int_eq(hst->current_attempt, 3);

}
END_TEST

/* control for the host case above: the service path restores the integer */
START_TEST(retention_data_for_services_current_attempt)
{

	/* has_been_checked must be set: an unchecked soft-state object is
	   promoted to hard state on load, which resets current_attempt */
	svc->has_been_checked = TRUE;
	svc->current_state = STATE_WARNING;
	svc->state_type = SOFT_STATE;
	svc->current_attempt = 2;

	ck_assert(OK == save_state_information(0));

	teardown_objects();
	setup_objects();

	ck_assert(OK == read_initial_state_information());
	ck_assert_int_eq(svc->current_attempt, 2);

}
END_TEST

/* the load path must mask service attributes with the service-specific
   masks, not the host masks: with a host mask that excludes the override
   bit and a service mask that does not, the retained override must still
   survive the round-trip */
START_TEST(retention_data_for_services_attribute_masks)
{
	unsigned long old_host_mask = retained_host_attribute_mask;
	unsigned long old_service_mask = retained_service_attribute_mask;
	unsigned long old_process_host_mask = retained_process_host_attribute_mask;
	unsigned long old_process_service_mask = retained_process_service_attribute_mask;

	/* the host mask excludes MODATTR_NORMAL_CHECK_INTERVAL, the service mask does not */
	retained_host_attribute_mask = MODATTR_NORMAL_CHECK_INTERVAL;
	retained_service_attribute_mask = 0;
	retained_process_host_attribute_mask = 0;
	retained_process_service_attribute_mask = 0;

	svc->modified_attributes |= MODATTR_NORMAL_CHECK_INTERVAL;
	svc->check_interval = 7.0;

	ck_assert(OK == save_state_information(0));

	teardown_objects();
	setup_objects();

	/* the load path gates the nonstatus section (which restores the
	   check interval) and the block-close attribute reset on the freshly
	   created object's flag, which comes from the config directive in a
	   real daemon (default TRUE) but is unset by create_service() */
	svc->retain_nonstatus_information = TRUE;

	ck_assert(OK == read_initial_state_information());
	ck_assert_double_eq(svc->check_interval, 7.0);
	ck_assert(svc->modified_attributes & MODATTR_NORMAL_CHECK_INTERVAL);

	retained_host_attribute_mask = old_host_mask;
	retained_service_attribute_mask = old_service_mask;
	retained_process_host_attribute_mask = old_process_host_mask;
	retained_process_service_attribute_mask = old_process_service_mask;

}
END_TEST

START_TEST(retention_missing_file_is_ok)
{
	nm_free(retention_file);
	retention_file = nm_strdup("/nonexistent/naemon-retention.dat");
	ck_assert(OK == read_initial_state_information());
}
END_TEST

/* a file that cannot be read completely must not count as loaded */
START_TEST(retention_read_error_is_reported)
{
	char dir[] = "/tmp/naemon-retention-XXXXXX";

	/* a directory opens fine, but every read fails with EISDIR */
	ck_assert(mkdtemp(dir) != NULL);
	nm_free(retention_file);
	retention_file = nm_strdup(dir);
	ck_assert(ERROR == read_initial_state_information());
	rmdir(dir);
}
END_TEST

Suite *
retention_suite(void)
{
	Suite *s = suite_create("Retention data");

	TCase *tc_retention_data_for_hosts_long_output = tcase_create("Retention data for hosts");
	TCase *tc_retention_data_for_services_long_output = tcase_create("Retention data for services");

	tcase_add_checked_fixture(tc_retention_data_for_hosts_long_output, setup, teardown);
	tcase_add_checked_fixture(tc_retention_data_for_services_long_output, setup, teardown);

	tcase_add_test(tc_retention_data_for_hosts_long_output, retention_data_for_hosts_long_output);
	tcase_add_test(tc_retention_data_for_hosts_long_output, retention_data_for_hosts_current_attempt);
	tcase_add_test(tc_retention_data_for_services_long_output, retention_data_for_services_long_output);
	tcase_add_test(tc_retention_data_for_services_long_output, retention_data_for_services_attribute_masks);
	tcase_add_test(tc_retention_data_for_services_long_output, retention_data_for_services_current_attempt);

	suite_add_tcase(s, tc_retention_data_for_hosts_long_output);
	suite_add_tcase(s, tc_retention_data_for_services_long_output);

	{
		TCase *tc_loading = tcase_create("Loading retention data");
		tcase_add_checked_fixture(tc_loading, setup, teardown);
		tcase_add_test(tc_loading, retention_missing_file_is_ok);
		tcase_add_test(tc_loading, retention_read_error_is_reported);
		suite_add_tcase(s, tc_loading);
	}
	return s;
}

int main(void)
{
	int number_failed = 0;
	Suite *s = retention_suite();
	SRunner *sr = srunner_create(s);
	srunner_run_all(sr, CK_ENV);
	number_failed = srunner_ntests_failed(sr);
	srunner_free(sr);
	return (number_failed == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
