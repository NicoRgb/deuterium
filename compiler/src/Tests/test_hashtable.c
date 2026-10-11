#include "testing.h"

#include "hashtable.h"

#include <stdint.h>

static test_result_t hashtable_starts_empty(void)
{
    hashtable_t table;
    hashtable_create(&table);
    TEST_ASSERT_EQ(0, table.count);
    TEST_ASSERT_EQ(0, table.tombstones);
    TEST_ASSERT_EQ(HT_INITIAL_CAPACITY, table.capacity);
    TEST_ASSERT_EQ(NULL, hashtable_get(&table, 17));
    hashtable_free(&table);
    TEST_ASSERT_EQ(NULL, table.entries);
    TEST_SUCCESS();
}

static test_result_t hashtable_inserts_and_retrieves_entries(void)
{
    hashtable_t table;
    hashtable_create(&table);
    int first = 1;
    int second = 2;

    hashtable_insert(&table, 41, &first);
    hashtable_insert(&table, 99, &second);
    TEST_ASSERT_EQ(2, table.count);
    TEST_ASSERT_EQ(&first, hashtable_get(&table, 41));
    TEST_ASSERT_EQ(&second, hashtable_get(&table, 99));
    TEST_ASSERT_EQ(NULL, hashtable_get(&table, 12));

    hashtable_free(&table);
    TEST_SUCCESS();
}

static test_result_t hashtable_updates_existing_values(void)
{
    hashtable_t table;
    hashtable_create(&table);
    int first = 1;
    int replacement = 2;

    hashtable_insert(&table, 7, &first);
    hashtable_insert(&table, 7, &replacement);
    TEST_ASSERT_EQ(1, table.count);
    TEST_ASSERT_EQ(&replacement, hashtable_get(&table, 7));

    hashtable_free(&table);
    TEST_SUCCESS();
}

static test_result_t hashtable_resolves_collisions(void)
{
    hashtable_t table;
    hashtable_create(&table);
    int first = 1;
    int second = 2;
    int third = 3;

    hashtable_insert(&table, 5, &first);
    hashtable_insert(&table, 5 + HT_INITIAL_CAPACITY, &second);
    hashtable_insert(&table, 5 + 2 * HT_INITIAL_CAPACITY, &third);
    TEST_ASSERT_EQ(&first, hashtable_get(&table, 5));
    TEST_ASSERT_EQ(&second, hashtable_get(&table, 5 + HT_INITIAL_CAPACITY));
    TEST_ASSERT_EQ(&third, hashtable_get(&table, 5 + 2 * HT_INITIAL_CAPACITY));

    hashtable_free(&table);
    TEST_SUCCESS();
}

static test_result_t hashtable_removes_without_breaking_probe_chains(void)
{
    hashtable_t table;
    hashtable_create(&table);
    int first = 1;
    int second = 2;
    int third = 3;
    uint64_t second_key = 5 + HT_INITIAL_CAPACITY;

    hashtable_insert(&table, 5, &first);
    hashtable_insert(&table, second_key, &second);
    hashtable_insert(&table, 5 + 2 * HT_INITIAL_CAPACITY, &third);
    hashtable_remove(&table, 5);
    TEST_ASSERT_EQ(2, table.count);
    TEST_ASSERT_EQ(1, table.tombstones);
    TEST_ASSERT_EQ(NULL, hashtable_get(&table, 5));
    TEST_ASSERT_EQ(&second, hashtable_get(&table, second_key));
    TEST_ASSERT_EQ(&third, hashtable_get(&table, 5 + 2 * HT_INITIAL_CAPACITY));

    hashtable_free(&table);
    TEST_SUCCESS();
}

static test_result_t hashtable_reuses_tombstones(void)
{
    hashtable_t table;
    hashtable_create(&table);
    int first = 1;
    int second = 2;

    hashtable_insert(&table, 13, &first);
    hashtable_remove(&table, 13);
    hashtable_insert(&table, 13 + HT_INITIAL_CAPACITY, &second);
    TEST_ASSERT_EQ(1, table.count);
    TEST_ASSERT_EQ(0, table.tombstones);
    TEST_ASSERT_EQ(&second, hashtable_get(&table, 13 + HT_INITIAL_CAPACITY));

    hashtable_free(&table);
    TEST_SUCCESS();
}

static test_result_t hashtable_ignores_removal_of_missing_keys(void)
{
    hashtable_t table;
    hashtable_create(&table);
    int value = 1;
    hashtable_insert(&table, 18, &value);
    hashtable_remove(&table, 99);
    TEST_ASSERT_EQ(1, table.count);
    TEST_ASSERT_EQ(0, table.tombstones);
    TEST_ASSERT_EQ(&value, hashtable_get(&table, 18));
    hashtable_free(&table);
    TEST_SUCCESS();
}

static test_result_t hashtable_grows_and_preserves_entries(void)
{
    hashtable_t table;
    hashtable_create(&table);
    enum { ENTRY_COUNT = 128 };

    for (uintptr_t i = 1; i <= ENTRY_COUNT; ++i)
        hashtable_insert(&table, (uint64_t)i, (void *)i);

    TEST_ASSERT(table.capacity > HT_INITIAL_CAPACITY);
    TEST_ASSERT_EQ(ENTRY_COUNT, table.count);
    for (uintptr_t i = 1; i <= ENTRY_COUNT; ++i)
        TEST_ASSERT_EQ((void *)i, hashtable_get(&table, (uint64_t)i));

    hashtable_free(&table);
    TEST_SUCCESS();
}

static test_result_t hashtable_hashes_string_and_integer_keys(void)
{
    TEST_ASSERT_EQ(hash_key_str("deuterium"), hash_key_str("deuterium"));
    TEST_ASSERT_NE(hash_key_str("deuterium"), hash_key_str("Deuterium"));
    TEST_ASSERT_EQ(hash_key_uint64_t(UINT64_C(42)), hash_key_uint64_t(UINT64_C(42)));
    TEST_ASSERT_NE(hash_key_uint64_t(UINT64_C(42)), hash_key_uint64_t(UINT64_C(43)));
    TEST_SUCCESS();
}

static test_result_t hashtable_accepts_string_key_helpers(void)
{
    hashtable_t table;
    hashtable_create(&table);
    int value = 9;
    ht_insert(&table, "compiler", &value);
    TEST_ASSERT_EQ(&value, ht_get(&table, "compiler"));
    ht_remove(&table, "compiler");
    TEST_ASSERT_EQ(NULL, ht_get(&table, "compiler"));
    hashtable_free(&table);
    TEST_SUCCESS();
}

void register_hashtable_tests(void)
{
    TEST_REGISTER(hashtable_starts_empty);
    TEST_REGISTER(hashtable_inserts_and_retrieves_entries);
    TEST_REGISTER(hashtable_updates_existing_values);
    TEST_REGISTER(hashtable_resolves_collisions);
    TEST_REGISTER(hashtable_removes_without_breaking_probe_chains);
    TEST_REGISTER(hashtable_reuses_tombstones);
    TEST_REGISTER(hashtable_ignores_removal_of_missing_keys);
    TEST_REGISTER(hashtable_grows_and_preserves_entries);
    TEST_REGISTER(hashtable_hashes_string_and_integer_keys);
    TEST_REGISTER(hashtable_accepts_string_key_helpers);
}
