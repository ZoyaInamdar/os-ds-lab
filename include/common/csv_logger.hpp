#pragma once

#include <cstdint>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

struct MetricRow {
    std::string component;
    std::string implementation;
    std::string workload;
    uint64_t seed{0};
    int trial{0};
    std::string param;
    std::string metric;
    double value{0.0};
};

class CSVLogger {
public:
    explicit CSVLogger(const std::string& filepath) : filepath_(filepath) {
        open_and_init();
    }

    ~CSVLogger() {
        if (file_.is_open()) {
            file_.flush();
            file_.close();
        }
    }

    // Disable copy, allow move
    CSVLogger(const CSVLogger&) = delete;
    CSVLogger& operator=(const CSVLogger&) = delete;

    CSVLogger(CSVLogger&& other) noexcept : filepath_(std::move(other.filepath_)) {
        std::lock_guard<std::mutex> lock(other.mutex_);
        file_ = std::move(other.file_);
    }

    CSVLogger& operator=(CSVLogger&& other) noexcept {
        if (this != &other) {
            std::lock(mutex_, other.mutex_);
            std::lock_guard<std::mutex> self_lock(mutex_, std::adopt_lock);
            std::lock_guard<std::mutex> other_lock(other.mutex_, std::adopt_lock);
            if (file_.is_open()) {
                file_.close();
            }
            filepath_ = std::move(other.filepath_);
            file_ = std::move(other.file_);
        }
        return *this;
    }

    void log(const MetricRow& row) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!file_.is_open()) {
            throw std::runtime_error("CSV file is not open: " + filepath_);
        }
        file_ << row.component << ","
              << row.implementation << ","
              << row.workload << ","
              << row.seed << ","
              << row.trial << ","
              << escape_csv(row.param) << ","
              << escape_csv(row.metric) << ","
              << std::setprecision(10) << row.value << "\n";
        file_.flush();
    }

    void log(const std::string& component,
             const std::string& implementation,
             const std::string& workload,
             uint64_t seed,
             int trial,
             const std::string& param,
             const std::string& metric,
             double value) {
        log(MetricRow{component, implementation, workload, seed, trial, param, metric, value});
    }

    const std::string& filepath() const {
        return filepath_;
    }

private:
    static std::string escape_csv(const std::string& str) {
        if (str.find(',') != std::string::npos || str.find('"') != std::string::npos ||
            str.find('\n') != std::string::npos) {
            std::string out = "\"";
            for (char c : str) {
                if (c == '"') out += "\"\"";
                else out += c;
            }
            out += "\"";
            return out;
        }
        return str;
    }

    void open_and_init() {
        // Check if file already exists and is non-empty
        bool file_has_content = false;
        {
            std::ifstream in(filepath_, std::ios::ate | std::ios::binary);
            if (in.is_open() && in.tellg() > 0) {
                file_has_content = true;
            }
        }

        file_.open(filepath_, std::ios::out | std::ios::app);
        if (!file_.is_open()) {
            throw std::runtime_error("Failed to open CSV file for writing: " + filepath_);
        }

        if (!file_has_content) {
            file_ << "component,implementation,workload,seed,trial,param,metric,value\n";
            file_.flush();
        }
    }

    std::string filepath_;
    std::ofstream file_;
    std::mutex mutex_;
};
