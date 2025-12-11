#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

#define DEVICE_PATH "/dev/iot_sensor"
#define LOG_PATH "/dev/iot_log"
#define BUFFER_SIZE 64
#define LOG_SIZE 1024

#define IOC_MAGIC 'k'
#define IOC_SET_SENSOR _IOW(IOC_MAGIC, 1, int)
#define IOC_SET_UNITS  _IOW(IOC_MAGIC, 2, int)
#define IOC_SET_RANGE  _IOW(IOC_MAGIC, 3, struct range)

struct range {
    int min;
    int max;
};

void print_dashboard(int fd, int log_fd, int sensor_type, int unit) {
    char buffer[BUFFER_SIZE];
    char log_buffer[LOG_SIZE];
    ssize_t bytes_read;
    struct timespec start, end;
    double latency;

    printf("\033[H\033[J");
    printf("=== IoT Sensor Dashboard ===\n");

    printf("Sensor Type: %s\n",
           sensor_type == 0 ? "Temperature" :
           sensor_type == 1 ? "Humidity" : "Pressure");

    if (sensor_type == 0)
        printf("Units: %s\n", unit == 0 ? "Celsius" : "Fahrenheit");

    clock_gettime(CLOCK_MONOTONIC, &start);
    bytes_read = read(fd, buffer, BUFFER_SIZE - 1);
    clock_gettime(CLOCK_MONOTONIC, &end);

    if (bytes_read < 0) {
        printf("Sensor Reading: Error (EIO)\n");
        return;
    }

    buffer[bytes_read] = '\0';
    latency = (end.tv_sec - start.tv_sec) * 1000.0 +
              (end.tv_nsec - start.tv_nsec) / 1e6;

    printf("Sensor Reading: %s", buffer);
    printf("Read Latency: %.2f ms\n\n", latency);

    bytes_read = read(log_fd, log_buffer, LOG_SIZE - 1);

    if (bytes_read > 0) {
        log_buffer[bytes_read] = '\0';
        printf("Recent Logs:\n%s\n", log_buffer);
    }
}

int main() {
    int fd = open(DEVICE_PATH, O_RDONLY);
    int log_fd = open(LOG_PATH, O_RDONLY);

    if (fd < 0 || log_fd < 0) {
        perror("Device open failed");
        return 1;
    }

    int sensor_type = 0;
    int unit = 0;
    struct range temp_range = {0, 50};

    ioctl(fd, IOC_SET_SENSOR, &sensor_type);
    ioctl(fd, IOC_SET_UNITS, &unit);
    ioctl(fd, IOC_SET_RANGE, &temp_range);

    while (1) {
        print_dashboard(fd, log_fd, sensor_type, unit);
        sleep(2);
    }

    close(fd);
    close(log_fd);
    return 0;
}
