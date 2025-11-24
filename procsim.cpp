#include "procsim.hpp"

#include <memory>
#include <iostream>
static std::unique_ptr<Processor> cpu = nullptr;
static bool DEBUG_MODE = true;
static bool LOG_MODE = true;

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
    if (DEBUG_MODE)
    {
        std::cout << "CYCLE\tOPERATION\tINSTRUCTION" << std::endl;
    }
    while (true)
    {
        cpu->inc_clock_cycle();
        /*
        cpu->retire();
        cpu->execute();
        */

        if (!cpu->schedule())
        {
            break;
        }
        cpu->dispatch();
        cpu->fetch();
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
}

// Processor implementation

Processor::Processor(uint64_t r, uint64_t k0, uint64_t k1, uint64_t k2, uint64_t f)
    : m_r(r), m_k0(k0), m_k1(k1), m_k2(k2), m_f(f), m_clock_cycle(0), m_next_tag(1)
{
    m_RS.reserve(2 * (m_k0 + m_k1 + m_k2));
    m_reg_file.resize(128, false);
    m_fu_ready[0] = true;
    m_fu_ready[1] = true;
    m_fu_ready[2] = true;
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
            inst->fetch_cycle = m_clock_cycle;
            inst->tag = m_next_tag++;
            inst->current_stage = STAGE_FETCH;
            if (DEBUG_MODE)
            {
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
    if (m_fetch_queue.empty() && m_clock_cycle > 1)
    {
        return;
    }
    while (!m_fetch_queue.empty())
    {
        auto inst = m_fetch_queue.front();
        m_fetch_queue.pop();
        inst->dispatch_cycle = m_clock_cycle;
        inst->current_stage = STAGE_DISPATCH;
        m_dispatch_queue.push(inst);
        if (DEBUG_MODE)
        {
            if (LOG_MODE)
            {
                std::cout << m_clock_cycle - 1 << "\tFETCHED\t" << inst->tag << std::endl;
            }
            std::cout << m_clock_cycle << "\tDISPATCHED\t" << inst->tag << std::endl;
        }
    }
    return;
}

bool Processor::schedule()
{
    // TODO: remove early break after execute and retire are implemented
    if (m_RS.size() == 2 * (m_k0 + m_k1 + m_k2))
    {
        return false;
    }

    if (m_dispatch_queue.empty() && m_RS.empty() && m_clock_cycle > 2)
    {
        return false;
    }

    // schedule as many instructions as possible or until RS is full
    while (!m_dispatch_queue.empty() && m_RS.size() < 2 * (m_k0 + m_k1 + m_k2))
    {
        auto inst = m_dispatch_queue.front();
        m_dispatch_queue.pop();
        inst->schedule_cycle = m_clock_cycle;
        inst->current_stage = STAGE_SCHEDULE;
        m_RS.push_back(inst);
        if (DEBUG_MODE)
        {
            if (LOG_MODE)
            {
                std::cout << m_clock_cycle - 1 << "\tDISPATCHED\t" << inst->tag << std::endl;
            }
        }
    }
    return true;
}

bool Processor::execute()
{
    // traverse RS and find as many instructions to execute as possible (limited by FU/data deps)
    for (const auto &inst : m_RS)
    {
        // check if instruction can be executed
        if (m_fu_ready[inst->op_code] && m_reg_file[inst->src_reg[0]] && m_reg_file[inst->src_reg[1]])
        {
            // mark FU as busy
            m_fu_ready[inst->op_code] = false;
            // mark dest reg as being written to
            m_reg_file[inst->dest_reg] = false;
            // set execute cycle
            inst->execute_cycle = m_clock_cycle;
            inst->current_stage = STAGE_EXECUTE;
            // move instruction to executing queue
            m_executing.push(inst);
            if (DEBUG_MODE)
            {
                if (LOG_MODE)
                {
                    std::cout << m_clock_cycle - 1 << "\tSCHEDULED\t" << inst->tag << std::endl;
                }
            }
        }
    }
    return {};
}