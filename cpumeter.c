/* @file  cpumeter.c
 * @brief The simple CPU usage meter to generate a tab-separated text file
 *        in order to generate a graph with MS office Excel software.
 * @note
 *  This file aims to avoid an unexpected CPU overhead while evaluating
    CPU load of the processes since 'top' command requires a big CPU usage.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <dirent.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <sys/time.h>
#include <sys/times.h>

// Please re-configure the below variables for your evaluation
#define	MAX_PROCESS_COUNT	256	/* Max. 256 concurrent processes */
#ifndef DEFAULT_INTERVAL
#define	DEFAULT_INTERVAL	500	/* 500ms */
#endif
#ifndef DEFAULT_SAMPLE_TIME
#define	DEFAULT_SAMPLE_TIME	20	/* 20 seconds */
#endif

typedef struct {
	int done;
	pid_t pid, pgid;
	char comm[16];
	unsigned long user, system;
	unsigned long long starttime;
} process_record;

typedef struct {
	clock_t sample_time;
	unsigned long cpu_user, cpu_nice, cpu_system, cpu_idle;
	unsigned long cpu_iowait, cpu_irq, cpu_softirq, cpu_steal;
	int num_process;
	process_record process_load[MAX_PROCESS_COUNT];
} load_record;

int g_record_count;
load_record *g_record_list;
int g_sample_count;

static const char *optstr = "to:";
static int t_flag = 0;
static char output_filename[256] = "cpumeter.txt";

/* /proc/PID/stat has a parenthesized command that may contain spaces and
 * parentheses. Split it before reading precisely the fields we use. */
static int parse_task_stat(char *line, process_record *task)
{
	char *open = strchr(line, '('), *close = strrchr(line, ')');
	char *end, *tok, *save;
	long pid, pgid;
	int field;
	size_t len;
	process_record parsed = {0};

	if (!open || !close || close <= open)
		return -1;
	errno = 0;
	pid = strtol(line, &end, 10);
	if (errno || end == line || end >= open || pid <= 0 || pid > INT_MAX)
		return -1;
	while (end < open && isspace((unsigned char)*end)) end++;
	if (end != open)
		return -1;
	parsed.pid = (pid_t)pid;
	len = (size_t)(close - open - 1);
	if (len >= sizeof(parsed.comm))
		len = sizeof(parsed.comm) - 1;
	memcpy(parsed.comm, open + 1, len);
	for (size_t i = 0; i < len; i++)
		if (strchr("\t\r\n", parsed.comm[i]))
			parsed.comm[i] = ' ';

	tok = strtok_r(close + 1, " \t\r\n", &save);
	for (field = 3; tok && field <= 22; field++, tok = strtok_r(NULL, " \t\r\n", &save)) {
		errno = 0;
		if (field == 5) {
			pgid = strtol(tok, &end, 10);
			if (errno || *end || pgid < 0 || pgid > INT_MAX) return -1;
			parsed.pgid = (pid_t)pgid;
		} else if (field == 14 || field == 15) {
			unsigned long ticks;
			if (*tok == '-') return -1;
			ticks = strtoul(tok, &end, 10);
			if (errno || *end) return -1;
			if (field == 14) parsed.user = ticks;
			else parsed.system = ticks;
		} else if (field == 22) {
			if (*tok == '-') return -1;
			parsed.starttime = strtoull(tok, &end, 10);
			if (errno || *end) return -1;
		}
	}
	if (field != 23)
		return -1;
	*task = parsed;
	return 0;
}

static int read_task_stat(const char *path, process_record *task)
{
	FILE *fp = fopen(path, "r");
	char *line = NULL;
	size_t capacity = 0;
	int result = -1;

	if (!fp) return -1;  /* process may have exited or be inaccessible */
	/* The command field can contain literal newlines, so read to EOF. */
	if (getdelim(&line, &capacity, '\0', fp) >= 0 && !ferror(fp))
		result = parse_task_stat(line, task);
	free(line);
	fclose(fp);
	return result;
}

static unsigned long counter_delta(unsigned long current, unsigned long previous)
{
	return current >= previous ? current - previous : 0;
}

void write_cpu_load(FILE *fp)
{
	unsigned long delta;
	unsigned long last_user, last_nice, last_system, last_idle;
	unsigned long last_iowait, last_irq, last_softirq, last_steal;
	int i;

	last_user = g_record_list[0].cpu_user;
	last_nice = g_record_list[0].cpu_nice;
	last_system = g_record_list[0].cpu_system;
	last_idle = g_record_list[0].cpu_idle;
	last_iowait = g_record_list[0].cpu_iowait;
	last_irq = g_record_list[0].cpu_irq;
	last_softirq = g_record_list[0].cpu_softirq;
	last_steal = g_record_list[0].cpu_steal;

	//	Write CPU user time.
	fprintf(fp,"%-20s","CPU User");
	for (i = 0; i < g_record_count; i++) {
		delta = counter_delta(g_record_list[i].cpu_user, last_user);
		fprintf(fp,"\t%lu",delta);
		last_user = g_record_list[i].cpu_user;
		g_record_list[i].cpu_user = delta;
	}
	fprintf(fp,"\n");
	//	Write CPU nice time.
	fprintf(fp,"%-20s","CPU Nice");
	for (i = 0; i < g_record_count; i++) {
		delta = counter_delta(g_record_list[i].cpu_nice, last_nice);
		fprintf(fp,"\t%lu",delta);
		last_nice = g_record_list[i].cpu_nice;
		g_record_list[i].cpu_nice = delta;
	}
	fprintf(fp,"\n");
	//	Write CPU system time.
	fprintf(fp,"%-20s","CPU System");
	for (i = 0; i < g_record_count; i++) {
		delta = counter_delta(g_record_list[i].cpu_system, last_system);
		fprintf(fp,"\t%lu",delta);
		last_system = g_record_list[i].cpu_system;
		g_record_list[i].cpu_system = delta;
	}
	fprintf(fp,"\n");
	//	Write CPU idle time.
	fprintf(fp,"%-20s","CPU Idle");
	for (i = 0; i < g_record_count; i++) {
		delta = counter_delta(g_record_list[i].cpu_idle, last_idle);
		fprintf(fp,"\t%lu",delta);
		last_idle = g_record_list[i].cpu_idle;
		g_record_list[i].cpu_idle = delta;
	}
	fprintf(fp,"\n");
	//	Write CPU iowait time.
	fprintf(fp,"%-20s","CPU I/O Wait");
	for (i = 0; i < g_record_count; i++) {
		delta = counter_delta(g_record_list[i].cpu_iowait, last_iowait);
		fprintf(fp,"\t%lu",delta);
		last_iowait = g_record_list[i].cpu_iowait;
		g_record_list[i].cpu_iowait = delta;
	}
	fprintf(fp,"\n");
	//	Write CPU IRQ time.
	fprintf(fp,"%-20s","CPU IRQ");
	for (i = 0; i < g_record_count; i++) {
		delta = counter_delta(g_record_list[i].cpu_irq, last_irq);
		fprintf(fp,"\t%lu",delta);
		last_irq = g_record_list[i].cpu_irq;
		g_record_list[i].cpu_irq = delta;
	}
	fprintf(fp,"\n");
	//	Write CPU softirq time.
	fprintf(fp,"%-20s","CPU Softirq");
	for (i = 0; i < g_record_count; i++) {
		delta = counter_delta(g_record_list[i].cpu_softirq, last_softirq);
		fprintf(fp,"\t%lu",delta);
		last_softirq = g_record_list[i].cpu_softirq;
		g_record_list[i].cpu_softirq = delta;
	}
	fprintf(fp,"\n");
	//	Write CPU steal time.
	fprintf(fp,"%-20s","CPU Steal");
	for (i = 0; i < g_record_count; i++) {
		delta = counter_delta(g_record_list[i].cpu_steal, last_steal);
		fprintf(fp,"\t%lu",delta);
		last_steal = g_record_list[i].cpu_steal;
		g_record_list[i].cpu_steal = delta;
	}
	fprintf(fp,"\n");
	//	Write CPU Total time.
	fprintf(fp,"%-20s","CPU Total");
	for (i = 0; i < g_record_count; i++) {
		delta =
			g_record_list[i].cpu_user +
			g_record_list[i].cpu_nice +
			g_record_list[i].cpu_system +
			g_record_list[i].cpu_idle +
			g_record_list[i].cpu_iowait +
			g_record_list[i].cpu_irq +
			g_record_list[i].cpu_softirq +
			g_record_list[i].cpu_steal;
		fprintf(fp,"\t%lu",delta);
	}
	fprintf(fp,"\n");
}

void write_process_load(FILE *fp,int record,int process)
{
	char dummy_string[256], *command_line;
	pid_t pid;
	unsigned long last_user, last_system;
	unsigned long long starttime;
	int previous_present = 1;
	unsigned long workload;
	int i, j;

	command_line = g_record_list[record].process_load[process].comm;
	pid = g_record_list[record].process_load[process].pid;
	starttime = g_record_list[record].process_load[process].starttime;

	//	Write process name.
	sprintf(dummy_string,"%s_%d",command_line,pid);
	fprintf(fp,"%-20s",dummy_string);

	//	Insert tabs.
	for (i = 0; i < record; i++) fprintf(fp,"\t");

	//	Write this process' load info.
	last_user = g_record_list[record].process_load[process].user;
	last_system = g_record_list[record].process_load[process].system;
	for (i = record; i < g_record_count; i++) {
		j = (i == record) ? process : 0;
		for (; j < g_record_list[i].num_process; j++) {
			if (g_record_list[i].process_load[j].done) continue;
			if (g_record_list[i].process_load[j].pid != pid) continue;
			if (g_record_list[i].process_load[j].starttime != starttime) continue;
			/* A task may rename itself while keeping its PID and start time. */
			workload = counter_delta(g_record_list[i].process_load[j].user, last_user)
				+ counter_delta(g_record_list[i].process_load[j].system, last_system);
			if (previous_present) fprintf(fp,"\t%lu",workload);
			else fprintf(fp,"\t");
			g_record_list[i].process_load[j].done = 1;
			last_user = g_record_list[i].process_load[j].user;
			last_system = g_record_list[i].process_load[j].system;
			break;
		}
		previous_present = j < g_record_list[i].num_process;
		if (!previous_present)
			fprintf(fp,"\t");
	}
	fprintf(fp,"\n");
}

int write_to_output_file(void)
{
//	struct timeval start_timeval, interval_timeval;
	clock_t start_timeval, interval_timeval;
	FILE *output_fp;
	int i, j, failed;
	long ticks = sysconf(_SC_CLK_TCK);
	if (g_record_count == 0 || ticks <= 0) return -1;

	//	1. Open output file.
	output_fp = fopen(output_filename,"w");
	if (!output_fp) { perror(output_filename); return -1; }

	//	2. Write table header.
	fprintf(output_fp,"%-20s","Time");
	start_timeval = g_record_list[0].sample_time;
	for (i = 0; i < g_record_count; i++) {
		interval_timeval = g_record_list[i].sample_time - start_timeval;
		fprintf(output_fp,"\t%ld.%02ld",
			(long)(interval_timeval / ticks),
			(long)((interval_timeval % ticks) * 100 / ticks));
	}
	fprintf(output_fp,"\n");

	//	3. Write global CPU load.
	write_cpu_load(output_fp);

	//	4. Start main loop to write each process load.
	for (i = 0; i < g_record_count; i++) {
		for (j = 0; j < g_record_list[i].num_process; j++) {
			if (g_record_list[i].process_load[j].done) continue;
			write_process_load( output_fp, i, j );
		}
	}

	failed = ferror(output_fp);
	if (fclose(output_fp) != 0) failed = 1;
	return failed ? -1 : 0;
}

int parse_cmdline(int argc,char *argv[])
{
	int c = 0;

	while (c != -1) {
		c = getopt(argc, argv, optstr);
		switch (c) {
		case -1: break;
		case 't':
			t_flag = 1;
			break;
		case 'o':
			if (strlen(optarg) >= sizeof(output_filename)) {
				fprintf(stderr, "Output filename is too long.\n");
				return -1;
			}
			memcpy(output_filename, optarg, strlen(optarg) + 1);
			break;
		default:
			return -1;
		}
	}
	return optind == argc ? 0 : -1;
}

int main(int argc,char *argv[])
{
	FILE *fp;

	//	1. Initialize variables.
	g_record_count = 0;
	g_record_list = NULL;
	g_sample_count = DEFAULT_SAMPLE_TIME * 1000 / DEFAULT_INTERVAL;

	//	2. Parse command-line options.
	if (parse_cmdline(argc, argv) != 0) {
		fprintf(stderr, "Usage: %s [-t] [-o output-file]\n", argv[0]);
		return 2;
	}

	//	3. Allocate buffer.
	g_record_list =
		(load_record *) malloc(sizeof(load_record) * g_sample_count);
	if (!g_record_list) {
		printf("malloc() error.\n");
		return -1;
	}
	//	First, touch the memory buffer.
	memset(g_record_list, 0, sizeof(load_record) * g_sample_count);

	//	4. Start main loop.
	for (; g_record_count < g_sample_count; g_record_count++) {
		DIR *dir_proc, *dir_task;
		struct dirent *dir_entry, *dir_thread_entry;
		char string_buffer[2048], dummy_string[PATH_MAX];
		int pcount;

#if 0
		if (gettimeofday(&g_record_list[g_record_count].sample_time,0)) {
			printf("gettimeofday() error.\n");
			break;
		}
#endif
		if ((g_record_list[g_record_count].sample_time = times(0)) == -1) {
			printf("times() error.\n");
			break;
		}

		//	4a. Open /proc/stat and get CPU usage time.
		fp = fopen("/proc/stat","r");
		if (!fp) {
			printf("fopen() for /proc/stat error.\n");
			break;
		}
		memset(string_buffer, 0, sizeof(string_buffer));
		if (!fgets(string_buffer, sizeof(string_buffer), fp)) {
			printf("fgets() for /proc/stat error.\n");
			fclose(fp);
			break;
		}
		fclose(fp);
		if (sscanf(string_buffer,
			"cpu  %lu %lu %lu %lu %lu %lu %lu %lu",
			&g_record_list[g_record_count].cpu_user,
			&g_record_list[g_record_count].cpu_nice,
			&g_record_list[g_record_count].cpu_system,
			&g_record_list[g_record_count].cpu_idle,
			&g_record_list[g_record_count].cpu_iowait,
			&g_record_list[g_record_count].cpu_irq,
			&g_record_list[g_record_count].cpu_softirq,
			&g_record_list[g_record_count].cpu_steal) < 4) {
			printf("sscanf() for /proc/stat error.\n");
			break;
		}

		//	4b. Seek /proc/[PID] directories, open /proc/[PID]/stat,
		//	    and get process usage time.
		dir_proc = opendir("/proc");
		if (!dir_proc) {
			printf("opendir() for /proc error.\n");
			break;
		}
		for (pcount = 0; pcount < MAX_PROCESS_COUNT && (dir_entry = readdir(dir_proc));) {
			if (!isdigit((unsigned char)dir_entry->d_name[0])) continue;
			if (snprintf(dummy_string, sizeof(dummy_string), "/proc/%s/stat",
				     dir_entry->d_name) >= (int)sizeof(dummy_string)) continue;
			if (read_task_stat(dummy_string, &g_record_list[g_record_count].process_load[pcount]) != 0)
				continue;
			pcount++;
			if (!t_flag || pcount >= MAX_PROCESS_COUNT) continue;

			if (snprintf(dummy_string, sizeof(dummy_string), "/proc/%s/task",
				     dir_entry->d_name) >= (int)sizeof(dummy_string)) continue;
			dir_task = opendir(dummy_string);
			if (!dir_task) continue;
			while (pcount < MAX_PROCESS_COUNT && (dir_thread_entry = readdir(dir_task))) {
				if (!isdigit((unsigned char)dir_thread_entry->d_name[0])) continue;
				if (strcmp(dir_entry->d_name, dir_thread_entry->d_name) == 0) continue;
				if (snprintf(dummy_string, sizeof(dummy_string), "/proc/%s/task/%s/stat",
					     dir_entry->d_name, dir_thread_entry->d_name) >= (int)sizeof(dummy_string)) continue;
				if (read_task_stat(dummy_string, &g_record_list[g_record_count].process_load[pcount]) == 0)
					pcount++;
			}
			closedir(dir_task);
		}
		closedir(dir_proc);

		g_record_list[g_record_count].num_process = pcount;

		//	4d. Sleep for a while.
		usleep(DEFAULT_INTERVAL * 1000);
	}

	//	5. Write data to output file.
	int result = write_to_output_file();
	free(g_record_list);
	return result != 0 || g_record_count != g_sample_count ? 1 : 0;
}
