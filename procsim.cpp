#include "procsim.hpp"

#include <memory>
#include <algorithm>
#include <iostream>

static std::unique_ptr<Processor> cpu = nullptr;
static bool DEBUG_MODE = false;
static bool LOG_MODE = false;

/**
 * Subroutine for initializing the processor. You may add and initialize any global or heap
 * variables as needed.
 * XXX: You're responsible for completing this routine
 *
 * @r number of result busses
 * @k0 Number of k0 FUs
 * @k1 Number of k1 FUs
 * @k2 Number of k2 FUs
 * @f Number of instructions to fetch
 */
void setup_proc(uint64_t r, uint64_t k0, uint64_t k1, uint64_t k2, uint64_t f)
{
    cpu.reset(new Processor(r, k0, k1, k2, f));
}

/**
 * Subroutine that simulates the processor.
 *   The processor should fetch instructions as appropriate, until all instructions have executed
 * XXX: You're responsible for completing this routine
 *
 * @p_stats Pointer to the statistics structure
 */
void run_proc(proc_stats_t *p_stats)
{
    if (DEBUG_MODE && LOG_MODE)
    {
        std::cout << "CYCLE\tOPERATION\tINSTRUCTION" << std::endl;
    }
    while (true)
    {
        cpu->inc_clock_cycle();
        if (!cpu->retire())
        {
            break;
        }
        cpu->complete();
        cpu->execute();
        cpu->schedule();
        cpu->dispatch();
        cpu->fetch();

        cpu->update_state();
    }
    if (DEBUG_MODE && !LOG_MODE)
    {
        cpu->print_output();
    }
}

/**
 * Subroutine for cleaning up any outstanding instructions and calculating overall statistics
 * such as average IPC, average fire rate etc.
 * XXX: You're responsible for completing this routine
 *
 * @p_stats Pointer to the statistics structure
 */
void complete_proc(proc_stats_t *p_stats)
{
    auto total_cycles = cpu->get_clock_cycle() - 2; // adjust for extra cycles in main loop
    auto total_retired = cpu->get_total_retired();
    p_stats->cycle_count = total_cycles;
    p_stats->retired_instruction = total_retired;
    p_stats->avg_inst_retired = (double)total_retired / (double)total_cycles;
    p_stats->avg_inst_fired = (double)cpu->get_total_fired() / (double)total_cycles;
    p_stats->avg_disp_size = (double)cpu->get_cumulative_disp_queue_size() / (double)total_cycles;
    p_stats->max_disp_size = cpu->get_max_disp_queue_size();
}

// Processor implementation

Processor::Processor(uint64_t r, uint64_t k0, uint64_t k1, uint64_t k2, uint64_t f)
    : m_r(r), m_k0(k0), m_k1(k1), m_k2(k2), m_f(f), m_clock_cycle(0), m_next_tag(1), m_total_retired(0), m_total_fired(0), m_max_disp_queue_size(0), m_cumulative_disp_queue_size(0)
{
    m_RS.reserve(2 * (m_k0 + m_k1 + m_k2));
    m_reg_file.resize(128, reg_entry());
    m_fu_ready[0] = m_k0;
    m_fu_ready[1] = m_k1;
    m_fu_ready[2] = m_k2;
}

Processor::~Processor()
{
}

void Processor::fetch()
{
    for (uint64_t i = 0; i < m_f; i++)
    {
        std::shared_ptr<proc_inst_t> inst(new proc_inst_t);
        if (read_instruction(inst.get()))
        {
            inst->tag = m_next_tag++;
            inst->current_stage = STAGE_FETCH;

            if (DEBUG_MODE)
            {
                inst->fetch_cycle = m_clock_cycle;
                m_instructions.push_back(inst);
            }
            m_fetch_queue.push(inst);
        }
        else
        {
            return;
        }
    }
}

void Processor::dispatch()
{
    while (!m_fetch_queue.empty())
    {
        auto inst = m_fetch_queue.front();
        m_fetch_queue.pop();
        inst->current_stage = STAGE_DISPATCH;
        m_dispatch_queue.push(inst);

        if (DEBUG_MODE)
        {
            inst->dispatch_cycle = m_clock_cycle;
            if (LOG_MODE)
            {
                std::cout << m_clock_cycle - 1 << "\tFETCHED\t" << inst->tag << std::endl;
            }
        }
    }

    m_max_disp_queue_size = std::max(m_max_disp_queue_size, (uint64_t)m_dispatch_queue.size());
    m_cumulative_disp_queue_size += m_dispatch_queue.size();
}

void Processor::schedule()
{
    // schedule as many instructions as possible or until RS is full
    while (!m_dispatch_queue.empty() && (m_RS.size() < 2 * (m_k0 + m_k1 + m_k2)))
    {
        auto inst = m_dispatch_queue.front();
        m_dispatch_queue.pop();
        inst->current_stage = STAGE_SCHEDULE;

        // read regfile and set src_ready flags
        if (inst->src_reg[0] != -1)
        {
            inst->src_ready[0] = m_reg_file[inst->src_reg[0]];
        }
        else
        {
            inst->src_ready[0] = reg_entry();
        }
        if (inst->src_reg[1] != -1)
        {
            inst->src_ready[1] = m_reg_file[inst->src_reg[1]];
        }
        else
        {
            inst->src_ready[1] = reg_entry();
        }

        // mark dest reg as not ready
        if (inst->dest_reg != -1)
        {
            m_reg_file[inst->dest_reg].ready = false;
            m_reg_file[inst->dest_reg].tag = inst->tag;
        }

        m_RS.push_back(inst);

        if (DEBUG_MODE)
        {
            inst->schedule_cycle = m_clock_cycle;
            if (LOG_MODE)
            {
                std::cout << m_clock_cycle - 1 << "\tDISPATCHED\t" << inst->tag << std::endl;
            }
        }
    }
}

void Processor::execute()
{
    // mark independent instructions (not already in EXECUTE stage) as ready to fire
    // traverse RS (tag ascending order)
    // find as many instructions to execute as possible (limited by FU/data deps)
    for (const auto &inst : m_RS)
    {
        // exit early if all FU are busy
        if ((m_fu_ready[0] == 0) && (m_fu_ready[1] == 0) && (m_fu_ready[2] == 0))
        {
            break;
        }

        // skip over if already executing/retired
        if (inst->current_stage != STAGE_SCHEDULE)
        {
            continue;
        }

        // check if instruction can be executed
        bool reg_independent = (inst->src_ready[0].ready && inst->src_ready[1].ready);
        auto op = inst->op_code == -1 ? 1 : inst->op_code;
        bool fu_independent = (m_fu_ready[op] > 0);
        bool independent = fu_independent && reg_independent;
        if (independent)
        {
            // mark FU as busy
            if (inst->op_code != -1)
            {
                m_fu_ready[inst->op_code]--;
            }
            else
            {
                m_fu_ready[1]--; // default to k1 FU
            }

            // set execute cycle
            inst->current_stage = STAGE_EXECUTE;

            // move instruction to executing queue
            // don't remove from RS until instruction is retired
            m_executing.push_back(inst);
            if (DEBUG_MODE)
            {
                inst->execute_cycle = m_clock_cycle;
                if (LOG_MODE)
                {
                    std::cout << m_clock_cycle - 1 << "\tSCHEDULED\t" << inst->tag << std::endl;
                }
            }
            m_total_fired++;
        }
    }
}

void Processor::complete()
{
    // complete instructions in tag order
    while (!m_executing.empty())
    {
        // complete the instruction with the lowest tag in the executing queue
        auto min_instr_iter = std::min_element(m_executing.begin(), m_executing.end(), [](const std::shared_ptr<proc_inst_t> &a, const std::shared_ptr<proc_inst_t> &b)
                                               { return a->tag < b->tag; });

        auto min_instr = *min_instr_iter;

        if (DEBUG_MODE && LOG_MODE)
        {
            std::cout << m_clock_cycle - 1 << "\tEXECUTED\t" << min_instr->tag << std::endl;
        }

        // add to completed list and remove from executing
        m_completed.push_back(min_instr);
        m_executing.erase(min_instr_iter);
    }

    uint32_t free_result_buses = m_r;
    // free resources for as many completed instructions as possible (free result buses)
    while (free_result_buses > 0 && !m_completed.empty())
    {
        auto instr = m_completed.front();
        m_completed.pop_front();
        // mark FU and dest reg as free
        if (instr->op_code != -1)
        {
            m_fu_ready[instr->op_code]++;
        }
        else
        {
            m_fu_ready[1]++; // default to k1 FU
        }

        // only mark dest reg as ready if it hasn't been overwritten by a newer instruction
        if (instr->dest_reg != -1)
        {
            if (m_reg_file[instr->dest_reg].tag == instr->tag)
            {
                m_reg_file[instr->dest_reg].ready = true;
                m_reg_file[instr->dest_reg].tag = -1;
            }
        }

        m_to_retire.push_back(instr);

        free_result_buses--;
    }
}

bool Processor::retire()
{
    // TODO: make more robust exit condition
    if (m_to_retire.empty() && m_fetch_queue.empty() && m_dispatch_queue.empty() && m_RS.empty() && m_executing.empty() && m_completed.empty() && m_clock_cycle > 1)
    {
        return false;
    }

    for (const auto &instr : m_to_retire)
    {
        instr->current_stage = STAGE_RETIRE;

        if (DEBUG_MODE)
        {
            if (LOG_MODE)
            {
                std::cout << m_clock_cycle - 1 << "\tSTATE UPDATE\t" << instr->tag << std::endl;
            }
        }
        m_to_delete.push_back(instr);
        m_total_retired++;
    }

    m_to_retire.clear();

    return true;
}

void Processor::update_state()
{
    for (const auto &instr : m_to_retire)
    {
        // forward completion of dest reg to RS
        if (instr->dest_reg != -1)
        {
            for (auto &rs_instr : m_RS)
            {
                // skip earlier instructions and those already executing
                if (rs_instr->tag <= instr->tag || rs_instr->current_stage == STAGE_EXECUTE)
                {
                    continue;
                }
                if (rs_instr->src_reg[0] == instr->dest_reg && rs_instr->src_ready[0].tag == instr->tag)
                {
                    rs_instr->src_ready[0].ready = true;
                    rs_instr->src_ready[0].tag = -1;
                }
                if (rs_instr->src_reg[1] == instr->dest_reg && rs_instr->src_ready[1].tag == instr->tag)
                {
                    rs_instr->src_ready[1].ready = true;
                    rs_instr->src_ready[1].tag = -1;
                }
            }
        }

        if (DEBUG_MODE)
        {
            instr->retire_cycle = m_clock_cycle;
        }
    }

    /*
    // TODO: unsure if instructions should be deleted after completion or once they get sent to result bus
    // remove completed instructions from RS
    for (const auto &instr : m_completed)
    {
        auto rs_iter = std::find_if(m_RS.begin(), m_RS.end(), [&](const std::shared_ptr<proc_inst_t> &a)
                                    { return a->tag == instr->tag; });
        if (rs_iter != m_RS.end())
        {
            m_RS.erase(rs_iter);
        }
    }
    */

    // remove instructions that were retired this cycle from RS
    for (const auto &instr : m_to_delete)
    {
        auto rs_iter = std::find_if(m_RS.begin(), m_RS.end(), [&](const std::shared_ptr<proc_inst_t> &a)
                                    { return a->tag == instr->tag; });
        if (rs_iter != m_RS.end())
        {
            m_RS.erase(rs_iter);
        }
    }
    m_to_delete.clear();
}

void Processor::print_output()
{
    std::cout << "INST\tFETCH\tDISP\tSCHED\tEXEC\tSTATE\n";
    for (const auto &inst : m_instructions)
    {
        std::cout << inst->tag
                  << "\t" << inst->fetch_cycle
                  << "\t" << inst->dispatch_cycle
                  << "\t" << inst->schedule_cycle
                  << "\t" << inst->execute_cycle
                  << "\t" << inst->retire_cycle
                  << std::endl;
    }
    std::cout << std::endl;
}