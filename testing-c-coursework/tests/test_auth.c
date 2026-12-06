#define _POSIX_C_SOURCE 200809L

#include "minitest.h"

#include <limits.h>
#include <unistd.h>

#include "unishop/auth.h"

static void check_password_policy(const char *password, int expected) {
    us_auth_t auth = {0};
    MT_ASSERT_INT_EQ(expected, us_auth_register(&auth, "user", password, "email"));
    MT_ASSERT_INT_EQ(expected == US_OK ? 1 : 0, auth.count);
}

static void test_password_cases(void) {
    static const struct {
        const char *label;
        const char *password;
        int status;
    } cases[] = {
        {"seven characters", "abcde12", US_ERR_ARGUMENT},
        {"eight characters", "abcdef12", US_OK},
        {"letters only", "abcdefgh", US_ERR_ARGUMENT},
        {"digits only", "12345678", US_ERR_ARGUMENT},
        {"letter and digit", "1A......", US_OK},
        {"empty password", "", US_ERR_ARGUMENT},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        MT_RUN_NAMED(cases[i].label, check_password_policy(cases[i].password, cases[i].status));
    }
}

static void test_registration_normalizes_and_rejects_duplicate(void) {
    us_auth_t auth;
    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "STudent", "Password1", "email"));
    MT_ASSERT_STR_EQ("student", auth.users[0].username);
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_auth_register(&auth, "student", "Password1", "email"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "STUDENT", "Password1", 0));
    MT_ASSERT_INT_EQ(1, auth.count);
}

static void test_registration_bounds(void) {
    us_auth_t auth = {0};
    char name[US_USER_MAX + 1];
    char email[US_EMAIL_MAX + 1];
    char password[1026];
    memset(name, 'a', sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    memset(email, 'e', sizeof(email) - 1);
    email[sizeof(email) - 1] = '\0';
    memset(password, 'a', sizeof(password) - 1);
    password[sizeof(password) - 2] = '1';
    password[sizeof(password) - 1] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, name, "Password1", "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "a", "Password1", email));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "a", password, "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "", "Password1", "e"));
    MT_ASSERT_INT_EQ(0, auth.count);
    auth.count = US_USERS_MAX;
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_auth_register(&auth, "a", "Password1", "e"));
    MT_ASSERT_INT_EQ(US_USERS_MAX, auth.count);
}

static void test_unique_salts_for_same_password(void) {
    us_auth_t auth = {0};
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "a", "Password1", "a"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "b", "Password1", "b"));
    MT_ASSERT_TRUE(memcmp(auth.users[0].password_salt, auth.users[1].password_salt,
                   US_SALT_BYTES) != 0);
    MT_ASSERT_TRUE(memcmp(auth.users[0].password_hash, auth.users[1].password_hash,
                   US_DIGEST_BYTES) != 0);
}

static void test_fifth_failure_and_recovery(void) {
    us_auth_t auth = {0};
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "a", "Password1", "a"));
    for (unsigned i = 1; i <= 5; ++i) {
        MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "a", "Otherpass1", 100));
        MT_ASSERT_INT_EQ(i, auth.users[0].failed_attempts);
        MT_ASSERT_INT_EQ(i < 5 ? 0 : 700, auth.users[0].locked_until);
    }
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "a", "Password1", 699));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "a", "Password1", 700));
    MT_ASSERT_INT_EQ(0, auth.users[0].failed_attempts);
    MT_ASSERT_INT_EQ(0, auth.users[0].locked_until);
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "a", "Otherpass1", 701));
    MT_ASSERT_INT_EQ(1, auth.users[0].failed_attempts);
}

static void test_success_before_lock_resets_counter(void) {
    us_auth_t auth = {0};
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "a", "Password1", "a"));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "a", "Otherpass1", 10));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "a", "Password1", 11));
    MT_ASSERT_INT_EQ(0, auth.users[0].failed_attempts);
}

static void test_failed_login_is_silent(void) {
    us_auth_t auth = {0};
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "a", "Password1", "a"));
    FILE *capture = tmpfile();
    MT_ASSERT_TRUE(capture != NULL);
    const int saved = dup(STDERR_FILENO);
    MT_ASSERT_TRUE(saved >= 0);
    fflush(stderr);
    MT_ASSERT_TRUE(dup2(fileno(capture), STDERR_FILENO) >= 0);
    int status = us_auth_login(&auth, "a", "Otherpass1", 10);
    fflush(stderr);
    const long length = ftell(capture);
    const int restored = dup2(saved, STDERR_FILENO);
    close(saved);
    fclose(capture);
    MT_ASSERT_TRUE(restored >= 0);
    MT_ASSERT_INT_EQ(US_ERR_AUTH, status);
    MT_ASSERT_INT_EQ(0, length);
}

static void integration_registration_reset_and_login(void) {
    us_auth_t auth = {0};
    char token[US_TOKEN_MAX];
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "USER", "Password1", "email"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "user", 100, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_TOKEN_MAX - 1, strlen(token));
    MT_ASSERT_INT_EQ(US_TOKEN_MAX - 1, strspn(token, "0123456789abcdef"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, "user", token, "short", 999));
    MT_ASSERT_INT_EQ(US_OK, us_auth_reset_password(&auth, "USER", token, "Newpass1", 999));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "user", token, "Newpass2", 999));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "USER", "Password1", 999));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "USER", "Newpass1", 1000));
}

static void test_reset_expiry_and_reissue(void) {
    us_auth_t auth = {0};
    char first[US_TOKEN_MAX];
    char second[US_TOKEN_MAX];
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "a", "Password1", "a"));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "a", "", "Newpass1", 0));
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "a", 100, first, sizeof(first)));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "a", first, "Newpass1", 1000));
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "a", 1001, second, sizeof(second)));
    MT_ASSERT_TRUE(strcmp(first, second) != 0);
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "a", first, "Newpass1", 1001));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "a", "short", "Newpass1", 1001));
}

static void test_token_output_and_deadline_bounds(void) {
    us_auth_t auth = {0};
    char token[US_TOKEN_MAX] = "unchanged";
    const time_t time_max = (time_t)((UINTMAX_C(1) << (sizeof(time_t) * CHAR_BIT - 1)) - 1);
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "a", "Password1", "a"));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_auth_issue_reset(&auth, "a", 0, token, US_TOKEN_MAX - 1));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_auth_issue_reset(&auth, "a", time_max, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_NOT_FOUND, us_auth_issue_reset(&auth, "x", 0, token, sizeof(token)));
    MT_ASSERT_STR_EQ("unchanged", token);
    auth.users[0].failed_attempts = 4;
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_auth_login(&auth, "a", "Otherpass1", time_max));
    MT_ASSERT_INT_EQ(4, auth.users[0].failed_attempts);
}

static void test_auth_arguments(void) {
    us_auth_t auth = {0};
    char token[US_TOKEN_MAX];
    us_auth_init(NULL);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(NULL, "a", "Password1", "a"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, NULL, "Password1", "a"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "a", NULL, "a"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "a", "Password1", NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(NULL, "a", "Password1", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, NULL, "Password1", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, "a", NULL, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, "a", "Password1", -1));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "a", "Password1", 0));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "", "Password1", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(NULL, "a", 0, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(&auth, NULL, 0, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(&auth, "a", 0, NULL, sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(&auth, "a", -1, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(NULL, "a", "", "Password1", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, NULL, "", "Password1", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, "a", NULL, "Password1", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, "a", "", NULL, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, "a", "", "Password1", -1));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "a", "", "Password1", 0));
    auth.count = US_USERS_MAX + 1;
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "a", "Password1", "a"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, "a", "Password1", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(&auth, "a", 0, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, "a", "", "Password1", 0));
}

int main(void) {
    test_password_cases();
    MT_RUN(test_registration_normalizes_and_rejects_duplicate);
    MT_RUN(test_registration_bounds);
    MT_RUN(test_unique_salts_for_same_password);
    MT_RUN(test_fifth_failure_and_recovery);
    MT_RUN(test_success_before_lock_resets_counter);
    MT_RUN(test_failed_login_is_silent);
    MT_RUN(integration_registration_reset_and_login);
    MT_RUN(test_reset_expiry_and_reissue);
    MT_RUN(test_token_output_and_deadline_bounds);
    MT_RUN(test_auth_arguments);
    return MT_RESULT();
}
