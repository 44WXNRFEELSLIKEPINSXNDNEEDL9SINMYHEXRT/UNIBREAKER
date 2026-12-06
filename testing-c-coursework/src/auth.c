#include "unishop/auth.h"

#include <string.h>

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#define PASSWORD_ITERATIONS 600000
#define PASSWORD_MAX 1024
#define LOGIN_LIMIT 5
#define LOCK_SECONDS 600
#define RESET_SECONDS 900

static int normalize_username(const char *username, char normalized[US_USER_MAX]) {
    const size_t length = strlen(username);
    if (length == 0 || length >= US_USER_MAX) {
        return US_ERR_ARGUMENT;
    }
    for (size_t i = 0; i < length; ++i) {
        const char c = username[i];
        normalized[i] = c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
    }
    normalized[length] = '\0';
    return US_OK;
}

static int validate_password(const char *password) {
    const size_t length = strlen(password);
    if (length < 8 || length > PASSWORD_MAX) {
        return US_ERR_ARGUMENT;
    }
    int has_letter = 0;
    int has_digit = 0;
    for (size_t i = 0; i < length; ++i) {
        const char c = password[i];
        has_letter |= (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        has_digit |= c >= '0' && c <= '9';
    }
    return has_letter && has_digit ? US_OK : US_ERR_ARGUMENT;
}

static int derive_password(const char *password, const unsigned char salt[US_SALT_BYTES],
                           unsigned char hash[US_DIGEST_BYTES]) {
    const size_t length = strlen(password);
    if (length > PASSWORD_MAX) {
        return US_ERR_ARGUMENT;
    }
    if (PKCS5_PBKDF2_HMAC(password, (int)length, salt, US_SALT_BYTES, PASSWORD_ITERATIONS,
                          EVP_sha256(), US_DIGEST_BYTES, hash) != 1) {
        return US_ERR_AUTH;
    }
    return US_OK;
}

static int store_password(us_user_t *user, const char *password) {
    unsigned char salt[US_SALT_BYTES];
    unsigned char hash[US_DIGEST_BYTES];
    if (RAND_bytes(salt, US_SALT_BYTES) != 1) {
        return US_ERR_AUTH;
    }
    const int status = derive_password(password, salt, hash);
    if (status == US_OK) {
        memcpy(user->password_salt, salt, sizeof(salt));
        memcpy(user->password_hash, hash, sizeof(hash));
    }
    OPENSSL_cleanse(hash, sizeof(hash));
    return status;
}

static us_user_t *find_user(us_auth_t *auth, const char *username) {
    for (size_t i = 0; i < auth->count; ++i) {
        if (strcmp(auth->users[i].username, username) == 0) {
            return &auth->users[i];
        }
    }
    return NULL;
}

static us_user_t *lookup_user(us_auth_t *auth, const char *username) {
    char normalized[US_USER_MAX];
    if (normalize_username(username, normalized) != US_OK) {
        return NULL;
    }
    return find_user(auth, normalized);
}

void us_auth_init(us_auth_t *auth) {
    if (auth) {
        OPENSSL_cleanse(auth, sizeof(*auth));
    }
}

int us_auth_register(us_auth_t *auth, const char *username, const char *password,
                     const char *email) {
    if (!auth || !username || !password || !email || auth->count > US_USERS_MAX) {
        return US_ERR_ARGUMENT;
    }
    us_user_t user = {0};
    const size_t email_length = strlen(email);
    if (normalize_username(username, user.username) != US_OK ||
        email_length >= sizeof(user.email) || validate_password(password) != US_OK) {
        return US_ERR_ARGUMENT;
    }
    if (find_user(auth, user.username)) {
        return US_ERR_STATE;
    }
    if (auth->count == US_USERS_MAX) {
        return US_ERR_RANGE;
    }
    const int status = store_password(&user, password);
    if (status == US_OK) {
        memcpy(user.email, email, email_length + 1);
        auth->users[auth->count++] = user;
    }
    return status;
}

int us_auth_login(us_auth_t *auth, const char *username, const char *password, time_t now) {
    if (!auth || !username || !password || now < 0 || auth->count > US_USERS_MAX) {
        return US_ERR_ARGUMENT;
    }
    us_user_t *user = lookup_user(auth, username);
    if (!user || now < user->locked_until) {
        return US_ERR_AUTH;
    }
    unsigned char digest[US_DIGEST_BYTES];
    const int status = derive_password(password, user->password_salt, digest);
    const int match = status == US_OK &&
                      CRYPTO_memcmp(digest, user->password_hash, sizeof(digest)) == 0;
    OPENSSL_cleanse(digest, sizeof(digest));
    if (status != US_OK) {
        return status;
    }
    if (match) {
        user->failed_attempts = 0;
        user->locked_until = 0;
        return US_OK;
    }
    const unsigned attempts = user->locked_until ? 1 : user->failed_attempts + 1;
    if (attempts >= LOGIN_LIMIT) {
        time_t until;
        if (__builtin_add_overflow(now, LOCK_SECONDS, &until)) {
            return US_ERR_RANGE;
        }
        user->locked_until = until;
        user->failed_attempts = LOGIN_LIMIT;
    } else {
        user->locked_until = 0;
        user->failed_attempts = attempts;
    }
    return US_ERR_AUTH;
}

static int hash_token(const char *token, unsigned char digest[US_DIGEST_BYTES]) {
    if (EVP_Digest(token, US_TOKEN_MAX - 1, digest, NULL, EVP_sha256(), NULL) != 1) {
        return US_ERR_AUTH;
    }
    return US_OK;
}

int us_auth_issue_reset(us_auth_t *auth, const char *username, time_t now,
                        char *token, size_t token_size) {
    if (!auth || !username || !token || now < 0 || auth->count > US_USERS_MAX) {
        return US_ERR_ARGUMENT;
    }
    if (token_size < US_TOKEN_MAX) {
        return US_ERR_RANGE;
    }
    us_user_t *user = lookup_user(auth, username);
    if (!user) {
        return US_ERR_NOT_FOUND;
    }
    time_t expires;
    if (__builtin_add_overflow(now, RESET_SECONDS, &expires)) {
        return US_ERR_RANGE;
    }
    unsigned char bytes[(US_TOKEN_MAX - 1) / 2];
    if (RAND_bytes(bytes, sizeof(bytes)) != 1) {
        return US_ERR_AUTH;
    }
    static const char hex[] = "0123456789abcdef";
    char encoded[US_TOKEN_MAX];
    for (size_t i = 0; i < sizeof(bytes); ++i) {
        encoded[2 * i] = hex[bytes[i] >> 4];
        encoded[2 * i + 1] = hex[bytes[i] & 15u];
    }
    encoded[US_TOKEN_MAX - 1] = '\0';
    OPENSSL_cleanse(bytes, sizeof(bytes));

    unsigned char digest[US_DIGEST_BYTES];
    const int status = hash_token(encoded, digest);
    if (status == US_OK) {
        memcpy(token, encoded, sizeof(encoded));
        memcpy(user->reset_digest, digest, sizeof(digest));
        user->reset_expires = expires;
    }
    OPENSSL_cleanse(encoded, sizeof(encoded));
    OPENSSL_cleanse(digest, sizeof(digest));
    return status;
}

int us_auth_reset_password(us_auth_t *auth, const char *username, const char *token,
                           const char *new_password, time_t now) {
    if (!auth || !username || !token || !new_password || now < 0 || auth->count > US_USERS_MAX) {
        return US_ERR_ARGUMENT;
    }
    us_user_t *user = lookup_user(auth, username);
    if (!user || user->reset_expires == 0 || now >= user->reset_expires ||
        strlen(token) != US_TOKEN_MAX - 1) {
        return US_ERR_AUTH;
    }
    unsigned char digest[US_DIGEST_BYTES];
    const int status = hash_token(token, digest);
    const int match = status == US_OK &&
                      CRYPTO_memcmp(digest, user->reset_digest, sizeof(digest)) == 0;
    OPENSSL_cleanse(digest, sizeof(digest));
    if (!match) {
        return US_ERR_AUTH;
    }
    if (validate_password(new_password) != US_OK) {
        return US_ERR_ARGUMENT;
    }
    const int changed = store_password(user, new_password);
    if (changed == US_OK) {
        OPENSSL_cleanse(user->reset_digest, sizeof(user->reset_digest));
        user->reset_expires = 0;
        user->failed_attempts = 0;
        user->locked_until = 0;
    }
    return changed;
}
