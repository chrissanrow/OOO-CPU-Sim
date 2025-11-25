#ifndef PROCSIM_HPP
#define PROCSIM_HPP

#include <cstdint>
#include <cstdio>
#include <vector>
#include <queue>
#include <deque>
#include <memory>

#define DEFAULT_K0 1
#define DEFAULT_K1 2
#define DEFAULT_K2 3
#define DEFAULT_R 8
#define DEFAULT_F 4

enum stage
{
    STAGE_FETCH,
    STAGE_DISPATCH,
    STAGE_SCHEDULE,
    STAGE_EXECUTE,
    STAGE_RETIRE
};

struct reg_entry
{
    reg_entry() : ready(true), tag(-1) {}
    bool ready;
    // owning tag for ROB tracking
    uint32_t tag;
};

typedef struct _proc_inst_t
{
    uint32_t instruction_address;
    int32_t op_code;
    int32_t src_reg[2];
    int32_t dest_reg;

    uint32_t tag;
    uint32_t fetch_cycle;
    uint32_t dispatch_cycle;
    uint32_t schedule_cycle;
    uint32_t execute_cycle;
    uint32_t retire_cycle;
    stage current_stage;

    reg_entry src_ready[2] = {
        reg_entry(),
        reg_entry()};

    // You may introduce other fields as needed

} proc_inst_t;

typedef struct _proc_stats_t
{
    float avg_inst_retired;
    float avg_inst_fired;
    float avg_disp_size;
    unsigned long max_disp_size;
    unsigned long retired_instruction;
    unsigned long cycle_count;
} proc_stats_t;

bool read_instruction(proc_inst_t *p_inst);

void setup_proc(uint64_t r, uint64_t k0, uint64_t k1, uint64_t k2, uint64_t f);
void run_proc(proc_stats_t *p_stats);
void complete_proc(proc_stats_t *p_stats);

class Processor
{
public:
    Processor(uint64_t r, uint64_t k0, uint64_t k1, uint64_t k2, uint64_t f);
    ~Processor();

    inline void inc_clock_cycle() { m_clock_cycle++; }

    // TODO: ensure all are void
    void fetch();
    void dispatch();
    void schedule();
    void execute();
    void complete();
    bool retire();
    // responsible for forwarding and deleting completed instructions to RS (end of half-cycle)
    void update_state();
    void print_output();

    inline uint64_t get_clock_cycle() const { return m_clock_cycle; }

    // STATS
    inline uint64_t get_total_retired() const { return m_total_retired; }
    inline uint64_t get_total_fired() const { return m_total_fired; }
    inline uint64_t get_max_disp_queue_size() const { return m_max_disp_queue_size; }
    inline uint64_t get_cumulative_disp_queue_size() const { return m_cumulative_disp_queue_size; }

private:
    uint64_t m_r, m_k0, m_k1, m_k2, m_f;
    uint64_t m_clock_cycle;

    // only for debug mode
    std::vector<std::shared_ptr<proc_inst_t>> m_instructions;
    // m_f instructions are fetched into this queue per cycle
    std::queue<std::shared_ptr<proc_inst_t>> m_fetch_queue;
    // all fetched instructions are dispatched into this queue
    std::queue<std::shared_ptr<proc_inst_t>> m_dispatch_queue;
    // reservation station
    std::vector<std::shared_ptr<proc_inst_t>> m_RS;
    // instructions currently executing
    std::vector<std::shared_ptr<proc_inst_t>> m_executing;
    // completed instructions waiting for their resources to be freed
    std::deque<std::shared_ptr<proc_inst_t>> m_completed;
    // completed instructions ready to be retired
    std::vector<std::shared_ptr<proc_inst_t>> m_to_retire;
    // completed instructions ready to be forwarded to RS (end of half-cycle)
    std::vector<std::shared_ptr<proc_inst_t>> m_to_forward;
    // retired instructions ready to be deleted from RS (end of half-cycle)
    std::vector<std::shared_ptr<proc_inst_t>> m_to_delete;

    // denotes whether each physical register is free
    std::vector<reg_entry> m_reg_file;
    // number of available FU for each type
    uint32_t m_fu_ready[3];

    uint32_t m_next_tag;

    // STATS
    uint64_t m_total_retired;
    uint64_t m_total_fired;
    uint64_t m_max_disp_queue_size;
    uint64_t m_cumulative_disp_queue_size;
};

#endif /* PROCSIM_HPP */
