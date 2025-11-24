#include "procsim.hpp"

#include <memory>
#include <iostream>
static std::unique_ptr<Processor> cpu = nullptr;
static bool DEBUG_MODE = true;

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
        std::cout << "CYCLE    OPERATION    INSTRUCTION" << std::endl;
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
}

Processor::~Processor()
{
}

void Processor::fetch()
{
    for (uint64_t i = 0; i < m_f; i++)
    {
        proc_inst_t *inst = new proc_inst_t();
        if (read_instruction(inst))
        {
            if (DEBUG_MODE)
            {
                std::cout << m_clock_cycle << "    FETCHED     " << inst->instruction_address << std::endl;
            }
            inst->fetch_cycle = m_clock_cycle;
            inst->current_stage = STAGE_FETCH;
            m_fetch_queue.push(*inst);
            delete inst;
        }
        else
        {
            delete inst;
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
        inst.dispatch_cycle = m_clock_cycle;
        inst.current_stage = STAGE_DISPATCH;
        inst.tag = m_next_tag++;
        m_dispatch_queue.push(inst);
        if (DEBUG_MODE)
        {
            std::cout << m_clock_cycle << "    DISPATCH     " << inst.tag << std::endl;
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
        inst.schedule_cycle = m_clock_cycle;
        inst.current_stage = STAGE_SCHEDULE;
        m_RS.push_back(inst);
        if (DEBUG_MODE)
        {
            std::cout << m_clock_cycle << "    SCHEDULE     " << inst.tag << std::endl;
        }
    }
    return true;
}

bool Processor::execute()
{
    return false;
}