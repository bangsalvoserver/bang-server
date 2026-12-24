#ifndef __SQLITE3_WRAPPER_H__
#define __SQLITE3_WRAPPER_H__

#include <stdexcept>
#include <string>
#include <utility>

#include <sqlite3.h>

namespace sql {

    struct sql_error : std::runtime_error {
        using std::runtime_error::runtime_error;
    };
    
    static void throw_if_sqlite3_error(int result) {
        if (result != SQLITE_OK) {
            throw sql_error(sqlite3_errstr(result));
        }
    }

    struct sqlite3_string {
        char *str = nullptr;

        sqlite3_string() = default;

        sqlite3_string(const sqlite3_string &) = delete;
        sqlite3_string &operator = (const sqlite3_string &) = delete;

        ~sqlite3_string() {
            if (str) {
                sqlite3_free(str);
            }
        }
    };

    struct sqlite3_statement {
        sqlite3 *db = nullptr;
        sqlite3_stmt *stmt = nullptr;

        sqlite3_statement(sqlite3 *db, sqlite3_stmt *stmt): db{db}, stmt{stmt} {}

        sqlite3_statement(const sqlite3_statement &) = delete;
        sqlite3_statement &operator = (const sqlite3_statement &) = delete;

        ~sqlite3_statement() {
            if (stmt) {
                sqlite3_finalize(stmt);
            }
        }

        void bind(int index, std::string_view value) {
            throw_if_sqlite3_error(sqlite3_bind_text(stmt, index, value.data(), value.size(), SQLITE_TRANSIENT));
        }

        void bind(int index, int value) {
            throw_if_sqlite3_error(sqlite3_bind_int(stmt, index, value));
        }

        void bind(int index, int64_t value) {
            throw_if_sqlite3_error(sqlite3_bind_int64(stmt, index, value));
        }

        void bind(int index, uint64_t value) {
            throw_if_sqlite3_error(sqlite3_bind_int64(stmt, index, value));
        }

        bool step() {
            int result = sqlite3_step(stmt);
            if (result != SQLITE_DONE && result != SQLITE_ROW) {
                throw sql_error(sqlite3_errmsg(db));
            }
            return result != SQLITE_DONE;
        }

        int column_int(int index) {
            return sqlite3_column_int(stmt, index);
        }

        int64_t column_int64(int index) {
            return sqlite3_column_int64(stmt, index);
        }

        uint64_t column_uint64(int index) {
            return sqlite3_column_int64(stmt, index);
        }

        std::string column_text(int index) {
            const unsigned char *text = sqlite3_column_text(stmt, index);
            int size = sqlite3_column_bytes(stmt, index);
            return text ? std::string(reinterpret_cast<const char *>(text), size) : std::string();
        }
    };

    struct sqlite3_view {
        sqlite3 *db = nullptr;

        explicit operator bool() const {
            return db != nullptr;
        }

        void exec_sql(const std::string &sql) {
            sqlite3_string errmsg;
            int result = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &errmsg.str);
            if (result != SQLITE_OK) {
                if (errmsg.str) {
                    throw sql_error(errmsg.str);
                } else {
                    throw sql_error(sqlite3_errstr(result));
                }
            }
        }

        sqlite3_statement prepare(std::string_view sql) {
            sqlite3_stmt *stmt = nullptr;
            throw_if_sqlite3_error(sqlite3_prepare_v2(db, sql.data(), sql.size(), &stmt, nullptr));
            return sqlite3_statement{db, stmt};
        }
    };

    // holds the connection mutex (recursive), shared by every user of the connection
    struct sqlite3_lock {
        sqlite3_mutex *mutex;

        explicit sqlite3_lock(sqlite3 *db): mutex{sqlite3_db_mutex(db)} {
            sqlite3_mutex_enter(mutex);
        }

        sqlite3_lock(const sqlite3_lock &) = delete;
        sqlite3_lock &operator = (const sqlite3_lock &) = delete;

        ~sqlite3_lock() {
            sqlite3_mutex_leave(mutex);
        }
    };

    // rolls back on destruction unless committed
    class sqlite3_transaction {
    private:
        sqlite3_view m_conn;
        bool m_committed = false;

    public:
        explicit sqlite3_transaction(sqlite3_view conn): m_conn{conn} {
            m_conn.exec_sql("BEGIN IMMEDIATE");
        }

        sqlite3_transaction(const sqlite3_transaction &) = delete;
        sqlite3_transaction &operator = (const sqlite3_transaction &) = delete;

        void commit() {
            m_conn.exec_sql("COMMIT");
            m_committed = true;
        }

        ~sqlite3_transaction() {
            if (!m_committed) {
                sqlite3_exec(m_conn.db, "ROLLBACK", nullptr, nullptr, nullptr);
            }
        }
    };

    struct sqlite3_connection : sqlite3_view {
        sqlite3_connection() = default;

        sqlite3_connection(const sqlite3_connection &) = delete;
        sqlite3_connection &operator = (const sqlite3_connection &) = delete;

        void init(const std::string &filename) {
            throw_if_sqlite3_error(sqlite3_open(filename.c_str(), &db));
        }

        ~sqlite3_connection() {
            if (db) {
                sqlite3_close(db);
            }
        }
    };
}

#endif