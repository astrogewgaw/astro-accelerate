#ifndef ASTRO_ACCELERATE_AA_PIPELINE_STAGES_HPP
#define ASTRO_ACCELERATE_AA_PIPELINE_STAGES_HPP

#include "aa_pipeline_context.hpp"

/**
 * \file aa_pipeline_stages.hpp
 * \brief The individual stages of the AstroAccelerate pipeline.
 *
 * \details Each stage is a free function operating on an aa_pipeline_context.
 * The stages are called in a fixed order by a runner:
 * aa_permitted_pipelines_generic calls them directly, aa_taskflow_pipeline
 * wires them into a Taskflow task graph.
 *
 * One pipeline step (one call of next()) processes one (time chunk, DM range)
 * pair:
 *
 * \verbatim
   step_prologue
   ddtr_step_begin
   if current_range == 0 and no error (chunk preamble):
     chunk_begin, load_chunk, zero_dm, input_normalization,
     corner_turn, old_rfi, chunk_end
   if no error (range body):
     range_begin, set_dedispersion_constants, binning, dedispersion,
     output_normalization, copy_to_host, single_pulse_search, range_end
   advance
   if error: cleanup_DDTR
   \endverbatim
 *
 * When all chunks are processed, each further step runs step_prologue and one
 * of ddtr_finish, periodicity, acceleration (FDAS) and jerk_search.
 *
 * Stages that depend on a component option check the option themselves, so
 * every stage can be called unconditionally in the order above.
 */

namespace astroaccelerate {
namespace aa_pipeline_stages {

//---------------------------------------------------------------> Setup and
// teardown
/** \brief Set the do_* flags from the requested components and options. */
void set_pipeline_flags(aa_pipeline_context& ctx);

/** \brief Allocate all host and device memory of the pipeline. Returns true on
 * success. */
bool allocate(aa_pipeline_context& ctx);

/** \brief Compute the bandpass average on the host if requested. Returns true
 * on success. */
bool input_data_preprocessing(aa_pipeline_context& ctx);

/** \brief Free the DDTR and SPD device buffers and the SPD host buffers.
 * Returns true on success. */
bool cleanup_DDTR(aa_pipeline_context& ctx);

/** \brief Free the host output buffer and the periodicity candidates; export
 * the time log if requested. */
bool cleanup(aa_pipeline_context& ctx);

//---------------------------------------------------------------> Every step
/** \brief Error checks and notices done at the start of every step. */
void step_prologue(aa_pipeline_context& ctx);

//---------------------------------------------------------------> DDTR step
/** \brief Start the overall timer on the very first step. */
void ddtr_step_begin(aa_pipeline_context& ctx);

// Chunk preamble (current_range == 0)
void chunk_begin(aa_pipeline_context& ctx);
void load_chunk(aa_pipeline_context& ctx);
void zero_dm(aa_pipeline_context& ctx);
void input_normalization(aa_pipeline_context& ctx);
void corner_turn(aa_pipeline_context& ctx);
void old_rfi(aa_pipeline_context& ctx);
void chunk_end(aa_pipeline_context& ctx);

// Range body
void range_begin(aa_pipeline_context& ctx);
void set_dedispersion_constants(aa_pipeline_context& ctx);
void binning(aa_pipeline_context& ctx);
void dedispersion(aa_pipeline_context& ctx);
void output_normalization(aa_pipeline_context& ctx);
void copy_to_host(aa_pipeline_context& ctx);
void single_pulse_search(aa_pipeline_context& ctx);
void range_end(aa_pipeline_context& ctx);

/** \brief Move to the next DM range, and to the next time chunk after the last
 * range. */
void advance(aa_pipeline_context& ctx);

//---------------------------------------------------------------> After all
// chunks
/** \brief Report DDTR throughput and free DDTR memory. */
void ddtr_finish(aa_pipeline_context& ctx);

/** \brief Periodicity search on the host output buffer. Returns false if it
 * already ran. */
bool periodicity(aa_pipeline_context& ctx);

/** \brief FDAS acceleration search on the host output buffer. Returns false if
 * it already ran. */
bool acceleration(aa_pipeline_context& ctx);

/** \brief Jerk search on the host output buffer. */
bool jerk_search(aa_pipeline_context& ctx);

} // namespace aa_pipeline_stages
} // namespace astroaccelerate

#endif // ASTRO_ACCELERATE_AA_PIPELINE_STAGES_HPP
