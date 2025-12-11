#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/device.h>
#include <linux/random.h>
#include <linux/semaphore.h>
#include <linux/time.h>
#include <linux/cdev.h>

#define DEVICE_NAME "iot_sensor"
#define LOG_DEVICE_NAME "iot_log"

#define MAX_SIZE 64
#define LOG_SIZE 1024
#define MAX_LOG_ENTRIES 50

#define IOC_MAGIC 'k'
#define IOC_SET_SENSOR _IOW(IOC_MAGIC, 1, int)
#define IOC_SET_UNITS  _IOW(IOC_MAGIC, 2, int)
#define IOC_SET_RANGE  _IOW(IOC_MAGIC, 3, struct sensor_range)

enum sensor_type { TEMP, HUMIDITY, PRESSURE };
enum temp_unit { CELSIUS, FAHRENHEIT };

struct sensor_range {
    int min;
    int max;
};

struct log_entry {
    char data[MAX_SIZE];
    ktime_t timestamp;
};

struct iot_device {
    enum sensor_type type;
    enum temp_unit unit;
    struct sensor_range range;

    struct semaphore sem;

    struct log_entry logs[MAX_LOG_ENTRIES];
    int log_index;

    struct cdev sensor_cdev;
    struct cdev log_cdev;
};

static struct iot_device device;
static dev_t sensor_dev_number, log_dev_number;
static struct class *sensor_class, *log_class;


static int device_open(struct inode *inode, struct file *file) {
    if (down_interruptible(&device.sem))
        return -ERESTARTSYS;
    return 0;
}

static int device_release(struct inode *inode, struct file *file) {
    up(&device.sem);
    return 0;
}

static ssize_t device_read(struct file *filp, char __user *buffer,
                           size_t length, loff_t *offset) {
    char data[MAX_SIZE];
    u32 rnd;

    if (*offset >= MAX_SIZE)
        return 0;

    get_random_bytes(&rnd, sizeof(rnd));

    if ((rnd % 100) < 5)
        return -EIO;

    int value = device.range.min +
                (rnd % (device.range.max - device.range.min + 1));

    switch (device.type) {
    case TEMP:
        snprintf(data, MAX_SIZE, "Temperature: %d %s\n",
                 value, device.unit == CELSIUS ? "C" : "F");
        break;
    case HUMIDITY:
        snprintf(data, MAX_SIZE, "Humidity: %d%%\n", value);
        break;
    case PRESSURE:
        snprintf(data, MAX_SIZE, "Pressure: %d hPa\n", value);
        break;
    }

    device.logs[device.log_index].timestamp = ktime_get();
    snprintf(device.logs[device.log_index].data, MAX_SIZE, "%s", data);
    device.log_index = (device.log_index + 1) % MAX_LOG_ENTRIES;

    int bytes = min((int)length, (int)(MAX_SIZE - *offset));
    if (copy_to_user(buffer, data + *offset, bytes))
        return -EFAULT;

    *offset += bytes;
    return bytes;
}

static long device_ioctl(struct file *file, unsigned int cmd,
                         unsigned long arg) {
    int sensor;
    struct sensor_range new_range;

    switch (cmd) {
    case IOC_SET_SENSOR:
        if (copy_from_user(&sensor, (int *)arg, sizeof(int)))
            return -EFAULT;
        if (sensor >= 0 && sensor <= 2)
            device.type = sensor;
        else
            return -EINVAL;
        break;

    case IOC_SET_UNITS:
        if (copy_from_user(&sensor, (int *)arg, sizeof(int)))
            return -EFAULT;
        if (device.type == TEMP &&
           (sensor == CELSIUS || sensor == FAHRENHEIT))
            device.unit = sensor;
        else
            return -EINVAL;
        break;

    case IOC_SET_RANGE:
        if (copy_from_user(&new_range, (struct sensor_range *)arg,
                           sizeof(struct sensor_range)))
            return -EFAULT;
        if (new_range.min < new_range.max)
            device.range = new_range;
        else
            return -EINVAL;
        break;

    default:
        return -ENOTTY;
    }
    return 0;
}

static ssize_t log_read(struct file *filp, char __user *buffer,
                        size_t length, loff_t *offset) {
    char log_data[LOG_SIZE];
    int len = 0;

    for (int i = 0; i < MAX_LOG_ENTRIES; i++)
        len += snprintf(log_data + len, LOG_SIZE - len,
                        "[%lld] %s",
                        ktime_to_ms(device.logs[i].timestamp),
                        device.logs[i].data);

    int bytes = min((int)length, (int)(len - *offset));
    if (copy_to_user(buffer, log_data + *offset, bytes))
        return -EFAULT;

    *offset += bytes;
    return bytes;
}

static struct file_operations sensor_fops = {
    .open = device_open,
    .release = device_release,
    .read = device_read,
    .unlocked_ioctl = device_ioctl
};

static struct file_operations log_fops = {
    .read = log_read
};


static int __init iot_sensor_init(void) {
    int ret;

    sema_init(&device.sem, 1);
    device.type = TEMP;
    device.unit = CELSIUS;
    device.range.min = 0;
    device.range.max = 50;
    device.log_index = 0;

    alloc_chrdev_region(&sensor_dev_number, 0, 1, DEVICE_NAME);
    cdev_init(&device.sensor_cdev, &sensor_fops);
    cdev_add(&device.sensor_cdev, sensor_dev_number, 1);
    sensor_class = class_create(DEVICE_NAME);
    device_create(sensor_class, NULL, sensor_dev_number, NULL, DEVICE_NAME);

    alloc_chrdev_region(&log_dev_number, 0, 1, LOG_DEVICE_NAME);
    cdev_init(&device.log_cdev, &log_fops);
    cdev_add(&device.log_cdev, log_dev_number, 1);
    log_class = class_create(LOG_DEVICE_NAME);
    device_create(log_class, NULL, log_dev_number, NULL, LOG_DEVICE_NAME);

    return 0;
}

static void __exit iot_sensor_exit(void) {
    device_destroy(sensor_class, sensor_dev_number);
    class_destroy(sensor_class);
    cdev_del(&device.sensor_cdev);
    unregister_chrdev_region(sensor_dev_number, 1);

    device_destroy(log_class, log_dev_number);
    class_destroy(log_class);
    cdev_del(&device.log_cdev);
    unregister_chrdev_region(log_dev_number, 1);
}

module_init(iot_sensor_init);
module_exit(iot_sensor_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Virtual IoT Multi-Sensor Driver");
