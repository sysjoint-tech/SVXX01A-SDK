#ifndef TOUCHSTONE_PARSER_H
#define TOUCHSTONE_PARSER_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    TOUCHSTONE_OK = 0,
    TOUCHSTONE_ERR_ARGUMENT = -1,
    TOUCHSTONE_ERR_OPEN = -2,
    TOUCHSTONE_ERR_READ = -3,
    TOUCHSTONE_ERR_REWIND = -4,
    TOUCHSTONE_ERR_PORTS = -5,
    TOUCHSTONE_ERR_PARAMETER = -6,
    TOUCHSTONE_ERR_REFERENCE = -7,
    TOUCHSTONE_ERR_POINTS = -8,
    TOUCHSTONE_ERR_CAPACITY = -9
} touchstone_status_t;

typedef int (*touchstone_read_fn)(void *context, uint8_t *buffer,
                                  size_t capacity, size_t *read_size);
typedef int (*touchstone_rewind_fn)(void *context);

typedef struct {
    void *context;
    touchstone_read_fn read;
    touchstone_rewind_fn rewind;
} touchstone_reader_t;

typedef struct {
    uint8_t expected_ports;
    uint16_t capacity;
    const int64_t *target_frequencies;
    uint16_t target_count;
    int64_t *output_frequencies;
    float (*s11)[2];
    float (*s21)[2];
} touchstone_request_t;

typedef struct {
    uint8_t ports;
    uint16_t output_points;
    uint32_t valid_records;
    uint32_t skipped_records;
    int64_t first_frequency;
    int64_t last_frequency;
    double source_reference;
} touchstone_result_t;



#ifndef TOUCHSTONE_HOST_TEST
#endif

#endif
