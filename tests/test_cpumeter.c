#define main cpumeter_program_main
#include "../cpumeter.c"
#undef main
#include <assert.h>

int main(void)
{
	char valid[] = "123 (name with ) par) S 1 2 3 4 5 6 7 8 9 10 100 50 0 0 20 0 1 0 98765";
	char malformed[] = "123 (broken name) S 1 2";
	process_record task;
	assert(parse_task_stat(valid, &task) == 0);
	assert(task.pid == 123 && task.pgid == 2);
	assert(strcmp(task.comm, "name with ) par") == 0);
	assert(task.user == 100 && task.system == 50 && task.starttime == 98765);
	assert(parse_task_stat(malformed, &task) != 0);
	char path[] = "/tmp/cpumeter-stat-XXXXXX";
	int fd = mkstemp(path);
	assert(fd >= 0);
	FILE *statfile = fdopen(fd, "w");
	assert(statfile);
	assert(fputs("123 (name\nwith ) par) S 1 2 3 4 5 6 7 8 9 10 100 50 0 0 20 0 1 0 98765\n", statfile) >= 0);
	assert(fclose(statfile) == 0);
	assert(read_task_stat(path, &task) == 0);
	assert(strcmp(task.comm, "name with ) par") == 0);
	assert(unlink(path) == 0);
	assert(counter_delta(2, 3) == 0);
	assert(counter_delta(3, 2) == 1);

	g_record_count = 4;
	g_record_list = calloc((size_t)g_record_count, sizeof(*g_record_list));
	assert(g_record_list);
	g_record_list[0].num_process = 1;
	g_record_list[0].process_load[0] = task;
	g_record_list[2].num_process = 1;
	g_record_list[2].process_load[0] = task;
	g_record_list[2].process_load[0].user += 10;
	g_record_list[3].num_process = 1;
	g_record_list[3].process_load[0] = task;
	g_record_list[3].process_load[0].starttime++; /* reused PID */
	FILE *fp = tmpfile();
	assert(fp);
	write_process_load(fp, 0, 0);
	rewind(fp);
	char line[128];
	assert(fgets(line, sizeof(line), fp));
	assert(strcmp(strchr(line, '\t'), "\t0\t\t\t\n") == 0);
	assert(g_record_list[3].process_load[0].done == 0);
	fclose(fp);
	free(g_record_list);

	/* Renaming is not PID reuse; consecutive samples remain one row. */
	g_record_count = 2;
	g_record_list = calloc((size_t)g_record_count, sizeof(*g_record_list));
	assert(g_record_list);
	g_record_list[0].num_process = g_record_list[1].num_process = 1;
	g_record_list[0].process_load[0] = task;
	g_record_list[1].process_load[0] = task;
	strcpy(g_record_list[1].process_load[0].comm, "renamed");
	g_record_list[1].process_load[0].user += 10;
	fp = tmpfile();
	assert(fp);
	write_process_load(fp, 0, 0);
	rewind(fp);
	assert(fgets(line, sizeof(line), fp));
	assert(strcmp(strchr(line, '\t'), "\t0\t10\n") == 0);
	assert(g_record_list[1].process_load[0].done);
	fclose(fp);
	free(g_record_list);
	return 0;
}
