/* The gateway's request parser must accept exactly what the API defines and nothing else. */
#include <stdio.h>
#include <string.h>
#include "json.h"

static int failures;

static int parse(const char *body, char *action, long *seconds)
{
    json_field_t f[] = {
        { .name = "action", .text = action, .text_size = 12 },
        { .name = "seconds", .is_number = 1, .number = seconds },
    };
    return json_read_object(body, strlen(body), f, 2);
}

static void expect(const char *body, int accepted)
{
    char action[12] = "";
    long seconds = 0;
    if ((parse(body, action, &seconds) == 0) != accepted) {
        printf("FAIL %s should be %s\n", body, accepted ? "accepted" : "rejected");
        failures++;
    }
}

int main(void)
{
    char action[12] = "";
    long seconds = 0;
    if (parse(" { \"action\" : \"load\" , \"seconds\" : 20 } ", action, &seconds) || strcmp(action, "load") ||
        seconds != 20) {
        printf("FAIL values not read\n");
        failures++;
    }
    expect("{}", 1);
    expect("", 0);
    expect("{", 0);
    expect("[]", 0);
    expect("{\"action\":\"load\"}x", 0);
    expect("{\"action\":\"load\",}", 0);
    expect("{\"role\":\"operator\"}", 0);
    expect("{\"action\":\"a\",\"action\":\"b\"}", 0);
    expect("{\"action\":{\"a\":1}}", 0);
    expect("{\"action\":\"a\\u0041\"}", 0);
    expect("{\"action\":\"far-too-long-a-value\"}", 0);
    expect("{\"action\":5}", 0);
    expect("{\"seconds\":\"5\"}", 0);
    expect("{\"seconds\":-1}", 0);
    expect("{\"seconds\":1.5}", 0);
    expect("{\"seconds\":9999999999}", 0);
    printf("%d failure(s)\n", failures);
    return failures != 0;
}
