#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fcntl.h"

#define STDIN_FD  0
#define STDOUT_FD 1
#define STDERR_FD 2

// Единицы времени
#define NANOSECONDS_PER_SECOND 1000000000UL
#define SECONDS_PER_MINUTE     60
#define MINUTES_PER_HOUR       60
#define HOURS_PER_DAY          24
#define SECONDS_PER_HOUR       (MINUTES_PER_HOUR * SECONDS_PER_MINUTE)
#define SECONDS_PER_DAY        (HOURS_PER_DAY * SECONDS_PER_HOUR)

// Формат вывода DD.MM.YYYY HH:MM:SS.nnnnnnnnn
#define DATE_FIELD_WIDTH       2
#define YEAR_FIELD_WIDTH       4
#define NANOSECOND_FIELD_WIDTH 9
#define OUTPUT_BUFFER_SIZE     64
#define DECIMAL_BASE           10

// Григорианский календарь
#define CIVIL_EPOCH_OFFSET_DAYS  719468
#define YEARS_PER_ERA            400
#define DAYS_PER_ERA             146097
#define DAYS_PER_4_YEARS         1460
#define DAYS_PER_100_YEARS       36524
#define DAYS_PER_COMMON_YEAR     365
#define YEARS_PER_LEAP_CYCLE     4
#define YEARS_PER_CENTURY        100
#define MONTHS_PER_CYCLE         5
#define DAYS_PER_MONTH_CYCLE     153
#define MONTH_CYCLE_OFFSET       2
#define MONTHS_MARCH_TO_DECEMBER 10
#define MARCH_MONTH_NUMBER       3
#define MONTHS_PER_YEAR          12
#define FEBRUARY_MONTH_NUMBER    2

// Разбор hexdump
#define HEX_DIGITS_PER_BYTE 2
#define BITS_PER_HEX_DIGIT  4
#define BITS_PER_BYTE       8

static void
days_to_civil_date(long days_since_epoch, int *year_out, int *month_out,
                   int *day_out)
{
  long shifted_days = days_since_epoch + CIVIL_EPOCH_OFFSET_DAYS;
  long era_index =
    (shifted_days >= 0 ? shifted_days : shifted_days - (DAYS_PER_ERA - 1)) /
    DAYS_PER_ERA;
  long day_of_era = shifted_days - era_index * DAYS_PER_ERA;
  long year_of_era =
    (day_of_era - day_of_era / DAYS_PER_4_YEARS +
     day_of_era / DAYS_PER_100_YEARS - day_of_era / (DAYS_PER_ERA - 1)) /
    DAYS_PER_COMMON_YEAR;
  long year = year_of_era + era_index * YEARS_PER_ERA;
  long day_of_year = day_of_era - (DAYS_PER_COMMON_YEAR * year_of_era +
                                   year_of_era / YEARS_PER_LEAP_CYCLE -
                                   year_of_era / YEARS_PER_CENTURY);
  long shifted_month = (MONTHS_PER_CYCLE * day_of_year + MONTH_CYCLE_OFFSET) /
                       DAYS_PER_MONTH_CYCLE;
  long day = day_of_year -
             (DAYS_PER_MONTH_CYCLE * shifted_month + MONTH_CYCLE_OFFSET) /
               MONTHS_PER_CYCLE +
             1;
  long month = shifted_month + (shifted_month < MONTHS_MARCH_TO_DECEMBER
                                  ? MARCH_MONTH_NUMBER
                                  : MARCH_MONTH_NUMBER - MONTHS_PER_YEAR);

  *year_out = (int)(year + (month <= FEBRUARY_MONTH_NUMBER));
  *month_out = (int)month;
  *day_out = (int)day;
}

static int
append_padded_number(char *buffer, int position, unsigned long value, int width)
{
  for (int digit_index = width - 1; digit_index >= 0; digit_index--) {
    buffer[position + digit_index] = '0' + value % DECIMAL_BASE;
    value /= DECIMAL_BASE;
  }
  return position + width;
}

static int
read_hex_stdin(uint64 *out)
{
  unsigned char bytes[sizeof(uint64)];
  int total_digits = HEX_DIGITS_PER_BYTE * (int)sizeof(uint64);
  int digit_count = 0;
  char character;

  while (digit_count < total_digits) {
    if (read(STDIN_FD, &character, sizeof(character)) !=
        (int)sizeof(character)) {
      return -1;
    }
    int digit_value;
    if (character >= '0' && character <= '9') {
      digit_value = character - '0';
    } else if (character >= 'a' && character <= 'f') {
      digit_value = character - 'a' + DECIMAL_BASE;
    } else if (character >= 'A' && character <= 'F') {
      digit_value = character - 'A' + DECIMAL_BASE;
    } else {
      continue;
    }
    if (digit_count % HEX_DIGITS_PER_BYTE == 0) {
      bytes[digit_count / HEX_DIGITS_PER_BYTE] = digit_value
                                                 << BITS_PER_HEX_DIGIT;
    } else {
      bytes[digit_count / HEX_DIGITS_PER_BYTE] |= digit_value;
    }
    digit_count++;
  }

  uint64 value = 0;
  for (int byte_index = (int)sizeof(uint64) - 1; byte_index >= 0;
       byte_index--) {
    value = (value << BITS_PER_BYTE) | bytes[byte_index];
  }
  *out = value;
  return 0;
}

int
main(int argc, char *argv[])
{
  uint64 nanoseconds_since_epoch;

  if (argc > 1 && argv[1][0] == '-' && argv[1][1] == '\0') {
    if (read_hex_stdin(&nanoseconds_since_epoch) < 0) {
      fprintf(STDERR_FD, "date: bad hex input\n");
      exit(1);
    }
  } else {
    char *device_path = argc > 1 ? argv[1] : "rtc";
    int rtc_fd = open(device_path, O_RDONLY);
    if (rtc_fd < 0) {
      fprintf(STDERR_FD, "date: cannot open %s\n", device_path);
      exit(1);
    }
    if (read(rtc_fd, &nanoseconds_since_epoch,
             sizeof(nanoseconds_since_epoch)) !=
        (int)sizeof(nanoseconds_since_epoch)) {
      fprintf(STDERR_FD, "date: read error\n");
      exit(1);
    }
    close(rtc_fd);
  }

  uint64 total_seconds = nanoseconds_since_epoch / NANOSECONDS_PER_SECOND;
  uint64 nanosecond_fraction = nanoseconds_since_epoch % NANOSECONDS_PER_SECOND;

  int year, month, day;
  days_to_civil_date((long)(total_seconds / SECONDS_PER_DAY), &year, &month,
                     &day);

  int seconds_of_day = (int)(total_seconds % SECONDS_PER_DAY);
  int hours = seconds_of_day / SECONDS_PER_HOUR;
  int minutes = (seconds_of_day % SECONDS_PER_HOUR) / SECONDS_PER_MINUTE;
  int seconds = seconds_of_day % SECONDS_PER_MINUTE;

  char output_buffer[OUTPUT_BUFFER_SIZE];
  int length = 0;
  length = append_padded_number(output_buffer, length, day, DATE_FIELD_WIDTH);
  output_buffer[length++] = '.';
  length = append_padded_number(output_buffer, length, month, DATE_FIELD_WIDTH);
  output_buffer[length++] = '.';
  length = append_padded_number(output_buffer, length, year, YEAR_FIELD_WIDTH);
  output_buffer[length++] = ' ';
  length = append_padded_number(output_buffer, length, hours, DATE_FIELD_WIDTH);
  output_buffer[length++] = ':';
  length =
    append_padded_number(output_buffer, length, minutes, DATE_FIELD_WIDTH);
  output_buffer[length++] = ':';
  length =
    append_padded_number(output_buffer, length, seconds, DATE_FIELD_WIDTH);
  output_buffer[length++] = '.';
  length = append_padded_number(output_buffer, length, nanosecond_fraction,
                                NANOSECOND_FIELD_WIDTH);
  output_buffer[length++] = '\n';
  write(STDOUT_FD, output_buffer, length);
  exit(0);
}