#include "aa_pipeline_stages.hpp"

#include <cuda.h>
#include <cuda_runtime.h>

#include <stdio.h>
#include <stdlib.h>
#include <string>

#include "aa_bin_gpu.hpp"
#include "aa_corner_turn.hpp"
#include "aa_dedisperse.hpp"
#include "aa_device_acceleration_fdas.hpp"
#include "aa_device_analysis.hpp"
#include "aa_device_jerk_search.hpp"
#include "aa_device_load_data.hpp"
#include "aa_device_periods.hpp"
#include "aa_device_rfi.hpp"
#include "aa_device_save_data.hpp"
#include "aa_host_cpu_msd.hpp"
#include "aa_log.hpp"
#include "aa_zero_dm.hpp"
#include "aa_zero_dm_outliers.hpp"

namespace astroaccelerate {
namespace aa_pipeline_stages {

namespace {

/** \brief Free a device pointer and set it to NULL, recording an error on
 * failure. */
template <typename T>
void free_device(aa_pipeline_context& ctx, T*& ptr, const char* name) {
  if(ptr == NULL)
    return;
  cudaError_t e = cudaFree(ptr);
  if(e != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_GPU_FREE_MEMORY_FAIL;
    LOG(log_level::error,
        "Cannot free " + std::string(name) + " memory (" +
            std::string(cudaGetErrorString(e)) + ")");
  }
  else {
    ptr = NULL;
  }
}

/** \brief Free a host pointer allocated with malloc and set it to NULL. */
template <typename T> void free_host(T*& ptr) {
  if(ptr != NULL) {
    free(ptr);
    ptr = NULL;
  }
}

/** \brief Record an error if the last CUDA call failed. */
void check_cuda_error(aa_pipeline_context& ctx,
                      const int            error_code,
                      const char*          where) {
  cudaError_t CUDA_error = cudaGetLastError();
  if(CUDA_error != cudaSuccess) {
    ctx.pipeline_error = error_code;
    LOG(log_level::error,
        "GPU error at " + std::string(where) + ". (" +
            std::string(cudaGetErrorString(CUDA_error)) + ")");
  }
}

/** \brief Allocate the GPU memory needed for dedispersion. */
bool allocate_gpu_memory_DDTR(aa_pipeline_context& ctx) {
  size_t free_memory = 0, total_memory = 0, required_memory = 0;
  cudaMemGetInfo(&free_memory, &total_memory);
  int    time_samps = ctx.t_processed[0][0] + ctx.maxshift;
  size_t gpu_inputsize =
      (size_t)time_samps * (size_t)ctx.nchans * sizeof(unsigned short);
  size_t gpu_outputsize = 0;
  if(ctx.nchans < ctx.max_ndms) {
    gpu_outputsize = (size_t)time_samps * (size_t)ctx.max_ndms * sizeof(float);
  }
  else {
    gpu_outputsize = (size_t)time_samps * (size_t)ctx.nchans * sizeof(float);
  }

  //---------------------------------> DEBUG info
  printf("\n\nMemory allocation for the DDTR\n");
  printf("Number of time samples: %d;\n", ctx.t_processed[0][0]);
  printf("maxshift: %d\n", ctx.maxshift);
  printf("Number of time samples + maxshift: %d;\n", time_samps);
  printf("Number of channels: %d\n", ctx.nchans);
  printf("Maximum number of DM-trials: %d;\n", ctx.max_ndms);
  printf("Available memory: %zu bytes = %0.3f MB;\n",
         free_memory,
         ((double)free_memory) / (1024.0 * 1024.0));
  printf("DDTR input size: %zu bytes = %0.3f MB;\n",
         gpu_inputsize,
         ((double)gpu_inputsize) / (1024.0 * 1024.0));
  printf("DDTR output size:  %zu bytes = %0.3f MB;\n",
         gpu_outputsize,
         ((double)gpu_outputsize) / (1024.0 * 1024.0));
  if(ctx.nchans > 8192) {
    printf("Channel shifts: %zu bytes = %0.3f MB;\n",
           ctx.nchans * sizeof(float),
           ((double)ctx.nchans * sizeof(float)) / (1024.0 * 1024.0));
    required_memory = required_memory + ctx.nchans * sizeof(float);
  }
  required_memory = required_memory + gpu_outputsize + gpu_inputsize;
  printf("Total memory required: %zu bytes = %0.3f MB;\n",
         required_memory,
         ((double)required_memory) / (1024.0 * 1024.0));

  //---------------------------------> Allocations
  cudaError_t e;
  e = cudaMalloc((void**)&ctx.d_DDTR_input, gpu_inputsize);
  if(e != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_DDTR_GPU_MEMORY_FAIL;
    LOG(log_level::error,
        "Could not allocate memory for d_DDTR_input using cudaMalloc (" +
            std::string(cudaGetErrorString(e)) + ")");
  }

  e = cudaMalloc((void**)&ctx.d_DDTR_output, gpu_outputsize);
  if(e != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_DDTR_GPU_MEMORY_FAIL;
    LOG(log_level::error,
        "Could not allocate memory for d_DDTR_output using cudaMalloc (" +
            std::string(cudaGetErrorString(e)) + ")");
  }
  cudaMemset(ctx.d_DDTR_output, 0, gpu_outputsize);

  if((ctx.nchans > 8192) && (ctx.nbits != 4)) {
    e = cudaMalloc((void**)&ctx.d_dm_shifts, ctx.nchans * sizeof(float));
    if(e != cudaSuccess) {
      ctx.pipeline_error = PIPELINE_ERROR_DDTR_GPU_MEMORY_FAIL;
      LOG(log_level::error,
          "Could not allocate memory for d_dm_shifts using cudaMalloc (" +
              std::string(cudaGetErrorString(e)) + ")");
    }
  }

  if((ctx.nchans > 4096) && (ctx.nbits == 4)) {
    e = cudaMalloc((void**)&ctx.d_dm_shifts, ctx.nchans * sizeof(float));
    if(e != cudaSuccess) {
      ctx.pipeline_error = PIPELINE_ERROR_DDTR_GPU_MEMORY_FAIL;
      LOG(log_level::error,
          "Could not allocate memory for d_dm_shifts (4-bit) using "
          "cudaMalloc (" +
              std::string(cudaGetErrorString(e)) + ")");
    }
  }

  // Allocation of bandpass normalization for zerodm
  e = cudaMalloc((void**)&ctx.d_bandpass_normalization,
                 ctx.nchans * sizeof(float));
  if(e != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_DDTR_GPU_MEMORY_FAIL;
    LOG(log_level::error,
        "Could not allocate memory for d_bandpass_normalization using "
        "cudaMalloc (" +
            std::string(cudaGetErrorString(e)) + ")");
  }

  return ctx.ok();
}

/** \brief Allocate memory for single pulse detection (SPD) on the host. */
void allocate_cpu_memory_SPD(aa_pipeline_context& ctx,
                             size_t               max_nDMs,
                             size_t               timesamples_per_chunk) {
  ctx.SPD_max_peak_size = (size_t)(max_nDMs * timesamples_per_chunk / 2);

  ctx.h_SPD_candidate_list_DM =
      (unsigned int*)malloc(ctx.SPD_max_peak_size * sizeof(unsigned int));
  ctx.h_SPD_candidate_list_TS =
      (unsigned int*)malloc(ctx.SPD_max_peak_size * sizeof(unsigned int));
  ctx.h_SPD_candidate_list_SNR =
      (float*)malloc(ctx.SPD_max_peak_size * sizeof(float));
  ctx.h_SPD_candidate_list_BW =
      (unsigned int*)malloc(ctx.SPD_max_peak_size * sizeof(unsigned int));
  if(ctx.h_SPD_candidate_list_DM == NULL ||
     ctx.h_SPD_candidate_list_TS == NULL ||
     ctx.h_SPD_candidate_list_SNR == NULL ||
     ctx.h_SPD_candidate_list_BW == NULL) {
    ctx.pipeline_error = PIPELINE_ERROR_HOST_MEMORY_FAIL;
    LOG(log_level::error,
        "Could not allocate memory on the host for single pulse detection "
        "candidates");
  }
}

/** \brief Allocate memory for single pulse detection (SPD) on the device. */
void allocate_gpu_memory_SPD(aa_pipeline_context&     ctx,
                             const unsigned long int& MSD_maxtimesamples,
                             const size_t&            MSD_profile_size) {
  cudaError_t e;

  e = cudaMalloc((void**)&ctx.m_d_MSD_workarea,
                 MSD_maxtimesamples * 5.5 * sizeof(float));
  if(e != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_SPDT_GPU_MEMORY_FAIL;
    LOG(log_level::error,
        "Could not allocate memory for d_MSD_workarea using cudaMalloc (" +
            std::string(cudaGetErrorString(e)) + ")");
  }

  e = cudaMalloc((void**)&ctx.m_d_SPDT_output_taps,
                 sizeof(ushort) * 2 * MSD_maxtimesamples);
  if(e != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_SPDT_GPU_MEMORY_FAIL;
    LOG(log_level::error,
        "Could not allocate memory for d_SPDT_output_taps using cudaMalloc (" +
            std::string(cudaGetErrorString(e)) + ")");
  }

  e = cudaMalloc((void**)&ctx.m_d_MSD_interpolated,
                 sizeof(float) * MSD_profile_size);
  if(e != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_SPDT_GPU_MEMORY_FAIL;
    LOG(log_level::error,
        "Could not allocate memory for d_MSD_interpolated cudaMalloc (" +
            std::string(cudaGetErrorString(e)) + ")");
  }
}

/**
 * \brief Allocate the host output buffer for the dedispersed data.
 * \details This array is used by periodicity, FDAS and jerk search.
 */
void allocate_memory_cpu_output(aa_pipeline_context& ctx) {
  const size_t nRanges = ctx.m_ddtr_strategy.get_nRanges();
  const int*   ndms    = ctx.m_ddtr_strategy.ndms_data();

  if(ctx.do_copy_DDTR_data_to_host) {
    ctx.m_output_buffer = (float***)malloc(nRanges * sizeof(float**));
    for(size_t i = 0; i < nRanges; i++) {
      int total_samps = 0;
      for(int k = 0; k < ctx.num_tchunks; k++) {
        total_samps += ctx.t_processed[i][k];
      }
      ctx.m_output_buffer[i] = (float**)malloc(ndms[i] * sizeof(float*));
      for(int j = 0; j < ndms[i]; j++) {
        ctx.m_output_buffer[i][j] =
            (float*)malloc((total_samps) * sizeof(float));
      }
    }
  }
}

} // namespace

//---------------------------------------------------------------> Setup

void set_pipeline_flags(aa_pipeline_context& ctx) {
  using component        = aa_pipeline::component;
  const auto& components = ctx.m_pipeline_components;

  ctx.do_dedispersion = true; // default component
  ctx.do_single_pulse_detection =
      components.find(component::analysis) != components.end();
  ctx.do_periodicity_search =
      components.find(component::periodicity) != components.end();
  ctx.do_fdas = components.find(component::fdas) != components.end();
  ctx.do_jerk = components.find(component::jerk) != components.end();

  ctx.do_copy_DDTR_data_to_host =
      ctx.has_option(aa_pipeline::component_option::copy_ddtr_data_to_host);
  if(ctx.do_periodicity_search)
    ctx.do_copy_DDTR_data_to_host = true;
  if(ctx.do_fdas)
    ctx.do_copy_DDTR_data_to_host = true;
  if(ctx.do_jerk)
    ctx.do_copy_DDTR_data_to_host = true;
}

bool allocate(aa_pipeline_context& ctx) {
  const aa_ddtr_strategy& ddtr = ctx.m_ddtr_strategy;
  ctx.num_tchunks              = ddtr.num_tchunks();

  // Copy t_processed into contiguous storage that can be passed on as int**.
  ctx.t_processed_storage = ddtr.t_processed();
  ctx.t_processed_rows.resize(ctx.t_processed_storage.size());
  for(size_t i = 0; i < ctx.t_processed_storage.size(); i++) {
    ctx.t_processed_rows[i] = ctx.t_processed_storage[i].data();
  }
  ctx.t_processed = ctx.t_processed_rows.data();

  ctx.dm_shifts         = ddtr.dmshifts();
  ctx.dmshifts          = ctx.dm_shifts.data();
  ctx.maxshift          = ddtr.maxshift();
  ctx.max_ndms          = ddtr.max_ndms();
  ctx.nchans            = ddtr.metadata().nchans();
  ctx.nbits             = ddtr.metadata().nbits();
  ctx.failsafe          = 0;
  ctx.inc               = 0;
  ctx.tsamp_original    = ddtr.metadata().tsamp();
  ctx.maxshift_original = ctx.maxshift;
  ctx.nRanges           = ddtr.get_nRanges();
  ctx.tstart_local      = 0.0;

  // Data for dedispersion
  ctx.d_DDTR_input  = NULL;
  ctx.d_DDTR_output = NULL;
  ctx.d_dm_shifts   = NULL;

  // Data for zero_dm
  ctx.d_bandpass_normalization = NULL;

  // Allocate GPU memory for dedispersion
  allocate_gpu_memory_DDTR(ctx);

  if(ddtr.bandpass_normalization_size() == (size_t)ctx.nchans) {
    cudaMemcpy(ctx.d_bandpass_normalization,
               ddtr.bandpass_normalization_pointer(),
               ctx.nchans * sizeof(float),
               cudaMemcpyHostToDevice);
  }
  else
    ctx.pipeline_error = PIPELINE_ERROR_ZERO_DM;

  // Allocate GPU memory for SPD (i.e. analysis)
  if(ctx.do_single_pulse_detection && ctx.ok()) {
    allocate_cpu_memory_SPD(ctx, ctx.max_ndms, ctx.t_processed[0][0]);
    allocate_gpu_memory_SPD(
        ctx,
        ctx.m_analysis_strategy.MSD_data_info(),
        ctx.m_analysis_strategy.MSD_profile_size_in_bytes());
  }

  ctx.c_h_PSR_power_candidates    = NULL;
  ctx.c_h_PSR_interbin_candidates = NULL;

  // Allocate memory for CPU output for periodicity
  if(ctx.ok()) {
    allocate_memory_cpu_output(ctx);
  }

  // Put the dm low, high, step struct contents into separate arrays again.
  // This is needed so that the kernel wrapper functions don't need to be
  // modified.
  ctx.dm_low.resize(ddtr.get_nRanges());
  ctx.dm_high.resize(ddtr.get_nRanges());
  ctx.dm_step.resize(ddtr.get_nRanges());
  ctx.inBin.resize(ddtr.get_nRanges());
  for(size_t i = 0; i < ddtr.get_nRanges(); i++) {
    ctx.dm_low[i]  = ddtr.dm(i).low;
    ctx.dm_high[i] = ddtr.dm(i).high;
    ctx.dm_step[i] = ddtr.dm(i).step;
    ctx.inBin[i]   = ddtr.dm(i).inBin;
  }

  ctx.memory_allocated = ctx.ok();
  return ctx.memory_allocated;
}

bool input_data_preprocessing(aa_pipeline_context& ctx) {
  if(ctx.has_option(aa_pipeline::component_option::set_bandpass_average)) {
    LOG(log_level::debug, "Calculating zero DM bandpass (average)... ");
    ctx.m_local_timer.Start();

    float* h_new_bandpass = new float[ctx.nchans];
    size_t nsamples       = ctx.m_ddtr_strategy.metadata().nsamples();

    call_cpu_msd(
        h_new_bandpass, ctx.m_input_buffer, (size_t)ctx.nchans, nsamples);

    cudaError_t cuda_error = cudaMemcpy(ctx.d_bandpass_normalization,
                                        h_new_bandpass,
                                        ctx.nchans * sizeof(float),
                                        cudaMemcpyHostToDevice);
    if(cuda_error != cudaSuccess) {
      ctx.pipeline_error = PIPELINE_ERROR_ZERO_DM;
    }
    delete[] h_new_bandpass;

    ctx.m_local_timer.Stop();
    ctx.time_log.adding("PREP", "Bandpass", ctx.m_local_timer.Elapsed());
  }

  return ctx.ok();
}

//---------------------------------------------------------------> Teardown

bool cleanup_DDTR(aa_pipeline_context& ctx) {
  LOG(log_level::debug, "DDTR -> Memory cleanup after de-dispersion");

  free_device(ctx, ctx.d_DDTR_input, "d_DDTR_input");
  free_device(ctx, ctx.d_DDTR_output, "d_DDTR_output");
  if(ctx.nchans > 8192 && ctx.nbits != 4) {
    free_device(ctx, ctx.d_dm_shifts, "d_dm_shifts");
  }
  if(ctx.nchans > 4096 && ctx.nbits == 4) {
    free_device(ctx, ctx.d_dm_shifts, "d_dm_shifts");
  }

  // d_bandpass_normalization is freed unconditionally, as before.
  cudaError_t e = cudaFree(ctx.d_bandpass_normalization);
  if(e != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_GPU_FREE_MEMORY_FAIL;
    LOG(log_level::error,
        "Cannot free d_bandpass_normalization memory: (" +
            std::string(cudaGetErrorString(e)) + ")");
  }
  else {
    ctx.d_bandpass_normalization = NULL;
  }

  //----------------- Single pulse memory de-allocation --->
  if(ctx.do_single_pulse_detection) {
    free_device(ctx, ctx.m_d_MSD_workarea, "d_MSD_workarea");
    free_device(ctx, ctx.m_d_SPDT_output_taps, "d_SPDT_output_taps");
    free_device(ctx, ctx.m_d_MSD_interpolated, "d_MSD_interpolated");

    free_host(ctx.h_SPD_candidate_list_DM);
    free_host(ctx.h_SPD_candidate_list_TS);
    free_host(ctx.h_SPD_candidate_list_SNR);
    free_host(ctx.h_SPD_candidate_list_BW);
  }

  return ctx.ok();
}

bool cleanup(aa_pipeline_context& ctx) {
  if(ctx.memory_allocated && !ctx.memory_cleanup) {
    LOG(log_level::debug,
        "Generic Pipeline -> Memory cleanup at the end of the pipeline");

    if(ctx.do_copy_DDTR_data_to_host) {
      const int* ndms = ctx.m_ddtr_strategy.ndms_data();
      for(int i = 0; i < ctx.nRanges; i++) {
        for(int j = 0; j < ndms[i]; j++) {
          free(ctx.m_output_buffer[i][j]);
        }
        free(ctx.m_output_buffer[i]);
      }
      free(ctx.m_output_buffer);
      ctx.m_output_buffer = NULL;
    }

    LOG(log_level::debug, "Generic Pipeline -> PSR Candidates cleanup");
    if(ctx.do_periodicity_search && ctx.periodicity_did_run) {
      ctx.c_PSR_power_candidates.Free_candidates();
      ctx.c_PSR_interbin_candidates.Free_candidates();

      free_host(ctx.c_h_PSR_power_candidates);
      free_host(ctx.c_h_PSR_interbin_candidates);
    }

    ctx.memory_cleanup = true;
  }

  if(ctx.has_option(aa_pipeline::component_option::timelog_export_to_file)) {
    ctx.time_log.print_to_file();
  }

  return true;
}

//---------------------------------------------------------------> Every step

void step_prologue(aa_pipeline_context& ctx) {
  if(!ctx.ok()) {
    // TODO: add error strings
    LOG(log_level::error, "Pipeline encountered an error.");
  }

  cudaError_t CUDA_error = cudaGetLastError();
  if(CUDA_error != cudaSuccess) {
    ctx.pipeline_error = PIPELINE_ERROR_GENERAL_GPU_ERROR;
    LOG(log_level::error,
        "GPU error at the pipeline start. (" +
            std::string(cudaGetErrorString(CUDA_error)) + ")");
  }

  printf("NOTICE: Pipeline start/resume run_pipeline_generic.\n");
}

//---------------------------------------------------------------> DDTR step

void ddtr_step_begin(aa_pipeline_context& ctx) {
  if(ctx.current_time_chunk == 0 && ctx.current_range == 0) {
    ctx.m_timer.Start();
  }
}

void chunk_begin(aa_pipeline_context& ctx) {
  ctx.m_ddtr_total_timer.Start();
  printf("\nNOTICE: t_processed:\t%d, %d",
         ctx.t_processed[0][ctx.current_time_chunk],
         ctx.current_time_chunk);
}

void load_chunk(aa_pipeline_context& ctx) {
  ctx.m_local_timer.Start();
  load_chunk_data(ctx.d_DDTR_input,
                  &ctx.m_input_buffer[(long int)(ctx.inc * ctx.nchans)],
                  ctx.t_processed[0][ctx.current_time_chunk],
                  ctx.maxshift_original,
                  ctx.nchans,
                  ctx.dmshifts,
                  ctx.d_dm_shifts,
                  ctx.nbits);
  ctx.m_local_timer.Stop();
  ctx.time_log.adding("DDTR", "Host_To_Device", ctx.m_local_timer.Elapsed());

  check_cuda_error(ctx, PIPELINE_ERROR_COPY_TO_DEVICE, "ZeroDM kernel");
}

void zero_dm(aa_pipeline_context& ctx) {
  const int nsamples =
      ctx.t_processed[0][ctx.current_time_chunk] + ctx.maxshift_original;
  if(ctx.has_option(aa_pipeline::component_option::zero_dm)) {
    LOG(log_level::debug, "Performing zero DM...");
    ctx.m_local_timer.Start();
    astroaccelerate::zero_dm(ctx.d_DDTR_input,
                             ctx.nchans,
                             nsamples,
                             ctx.nbits,
                             ctx.d_bandpass_normalization);
    ctx.m_local_timer.Stop();
    ctx.time_log.adding("DDTR", "Zero_DM", ctx.m_local_timer.Elapsed());
  }
  else if(ctx.has_option(
              aa_pipeline::component_option::zero_dm_with_outliers)) {
    LOG(log_level::debug, "Performing zero DM with outliers...");
    ctx.m_local_timer.Start();
    zero_dm_outliers(ctx.d_DDTR_input,
                     ctx.nchans,
                     nsamples,
                     ctx.nbits,
                     ctx.d_bandpass_normalization);
    ctx.m_local_timer.Stop();
    ctx.time_log.adding(
        "DDTR", "Zero_DM_outliers", ctx.m_local_timer.Elapsed());
  }

  check_cuda_error(ctx, PIPELINE_ERROR_ZERO_DM, "ZeroDM kernel");
}

void input_normalization(aa_pipeline_context& ctx) {
  if(ctx.has_option(aa_pipeline::component_option::input_DDTR_normalization)) {
    LOG(log_level::debug, "Performing input DDTR normalization...");
    ctx.m_local_timer.Start();
    size_t nTimesamples =
        ctx.t_processed[0][ctx.current_time_chunk] + ctx.maxshift_original;
    zero_dm_normalization_dm(
        ctx.d_DDTR_input, ctx.nchans, nTimesamples, ctx.nbits);
    ctx.m_local_timer.Stop();
    ctx.time_log.adding("DDTR", "input_DDTR_norm", ctx.m_local_timer.Elapsed());
  }
}

void corner_turn(aa_pipeline_context& ctx) {
  ctx.m_local_timer.Start();
  corner_turn_SM_inplace((unsigned short*)ctx.d_DDTR_input,
                         (unsigned short*)ctx.d_DDTR_output,
                         (size_t)ctx.nchans,
                         (size_t)(ctx.t_processed[0][ctx.current_time_chunk] +
                                  ctx.maxshift_original));
  ctx.m_local_timer.Stop();
  ctx.time_log.adding("DDTR", "Corner_Turn", ctx.m_local_timer.Elapsed());

  check_cuda_error(ctx, PIPELINE_ERROR_CORNER_TURN, "Corner turn");
}

void old_rfi(aa_pipeline_context& ctx) {
  if(ctx.has_option(aa_pipeline::component_option::old_rfi)) {
    printf("\nPerforming old GPU rfi...");
    ctx.m_local_timer.Start();
    rfi_gpu(ctx.d_DDTR_input,
            ctx.nchans,
            ctx.t_processed[0][ctx.current_time_chunk] + ctx.maxshift_original);
    ctx.m_local_timer.Stop();
    ctx.time_log.adding("DDTR", "RFI_GPU", ctx.m_local_timer.Elapsed());

    check_cuda_error(ctx, PIPELINE_ERROR_RFI, "RFI");
  }
}

void chunk_end(aa_pipeline_context& ctx) {
  ctx.oldBin = 1;
  ctx.m_ddtr_total_timer.Stop();
  ctx.time_log.adding("DDTR", "total", ctx.m_ddtr_total_timer.Elapsed());
}

void range_begin(aa_pipeline_context& ctx) {
  ctx.m_ddtr_total_timer.Start();
  const int dm_range = ctx.current_range;
  ctx.tsamp          = ctx.tsamp_original * ((float)ctx.inBin[dm_range]);
  printf("\n\nNOTICE: %f\t%f\t%f\t%d\n",
         ctx.m_ddtr_strategy.dm(dm_range).low,
         ctx.m_ddtr_strategy.dm(dm_range).high,
         ctx.m_ddtr_strategy.dm(dm_range).step,
         ctx.m_ddtr_strategy.ndms(dm_range));
  printf("\nAmount of telescope time processed: %f\n", ctx.tstart_local);

  ctx.maxshift = ctx.maxshift_original / ctx.inBin[dm_range];
}

void set_dedispersion_constants(aa_pipeline_context& ctx) {
  cudaDeviceSynchronize();
  ctx.m_local_timer.Start();
  astroaccelerate::set_dedispersion_constants(
      ctx.t_processed[ctx.current_range][ctx.current_time_chunk], ctx.maxshift);
  ctx.m_local_timer.Stop();
  ctx.time_log.adding("DDTR", "Host_To_Device", ctx.m_local_timer.Elapsed());

  check_cuda_error(ctx, PIPELINE_ERROR_COPY_TO_HOST, "Dedispersion");
}

void binning(aa_pipeline_context& ctx) {
  const int dm_range = ctx.current_range;
  if(ctx.inBin[dm_range] > ctx.oldBin) {
    ctx.m_local_timer.Start();
    bin_gpu(ctx.d_DDTR_input,
            ctx.d_DDTR_output,
            ctx.nchans,
            ctx.t_processed[dm_range - 1][ctx.current_time_chunk] +
                ctx.maxshift * ctx.inBin[dm_range]);
    ctx.m_local_timer.Stop();
    ctx.time_log.adding("DDTR", "Binning", ctx.m_local_timer.Elapsed());

    check_cuda_error(ctx, PIPELINE_ERROR_BINNING, "Binning");
  }
}

void dedispersion(aa_pipeline_context& ctx) {
  const int  dm_range = ctx.current_range;
  const int* ndms     = ctx.m_ddtr_strategy.ndms_data();

  ctx.m_local_timer.Start();
  int kernel_error =
      dedisperse(dm_range,
                 ctx.t_processed[dm_range][ctx.current_time_chunk],
                 ctx.inBin.data(),
                 ctx.dmshifts,
                 ctx.d_DDTR_input,
                 ctx.d_DDTR_output,
                 ctx.d_dm_shifts,
                 ctx.nchans,
                 &ctx.tsamp,
                 ctx.dm_low.data(),
                 ctx.dm_step.data(),
                 ndms,
                 ctx.nbits,
                 ctx.failsafe);
  ctx.m_local_timer.Stop();
  ctx.time_log.adding("DDTR", "Dedispersion", ctx.m_local_timer.Elapsed());

  if(kernel_error != 0) {
    ctx.pipeline_error = PIPELINE_ERROR_DEDISPERSION;
    LOG(log_level::error, "GPU error at Dedispersion.");
  }
}

void output_normalization(aa_pipeline_context& ctx) {
  if(ctx.has_option(aa_pipeline::component_option::output_DDTR_normalization)) {
    LOG(log_level::debug, "Performing output DDTR normalization...");
    const int dm_range = ctx.current_range;
    ctx.m_local_timer.Start();
    size_t nTimesamples = ctx.t_processed[dm_range][ctx.current_time_chunk];
    size_t nDMs         = ctx.m_ddtr_strategy.ndms_data()[dm_range];
    post_DDTR_normalization(ctx.d_DDTR_output, nTimesamples, nDMs);
    ctx.m_local_timer.Stop();
    ctx.time_log.adding(
        "DDTR", "output_DDTR_norm", ctx.m_local_timer.Elapsed());
  }
}

void copy_to_host(aa_pipeline_context& ctx) {
  if(ctx.do_copy_DDTR_data_to_host) {
    ctx.m_local_timer.Start();
    save_data_offset_stream(ctx.current_range,
                            ctx.current_time_chunk,
                            ctx.t_processed,
                            ctx.inc,
                            ctx.inBin.data(),
                            ctx.m_ddtr_strategy.ndms_data(),
                            ctx.d_DDTR_output,
                            ctx.m_output_buffer);
    ctx.m_local_timer.Stop();
    ctx.time_log.adding("DDTR", "Device_To_Host", ctx.m_local_timer.Elapsed());
  }
  ctx.m_ddtr_total_timer.Stop();
  ctx.time_log.adding("DDTR", "total", ctx.m_ddtr_total_timer.Elapsed());
}

void single_pulse_search(aa_pipeline_context& ctx) {
  if(ctx.do_single_pulse_detection && ctx.ok()) {
    const int       dm_range     = ctx.current_range;
    const bool      dump_to_disk = true;
    const bool      dump_to_user = false;
    analysis_output output;
    ctx.SPD_nCandidates = 0;
    bool SPDT_no_error =
        analysis_GPU(ctx.h_SPD_candidate_list_DM,
                     ctx.h_SPD_candidate_list_TS,
                     ctx.h_SPD_candidate_list_SNR,
                     ctx.h_SPD_candidate_list_BW,
                     &ctx.SPD_nCandidates,
                     ctx.SPD_max_peak_size,
                     dm_range,
                     ctx.tstart_local,
                     ctx.t_processed[dm_range][ctx.current_time_chunk],
                     ctx.inBin[dm_range],
                     &ctx.maxshift,
                     ctx.max_ndms,
                     ctx.m_ddtr_strategy.ndms_data(),
                     ctx.m_analysis_strategy.sigma_cutoff(),
                     ctx.m_analysis_strategy.sigma_constant(),
                     ctx.m_analysis_strategy.max_boxcar_width_in_sec(),
                     ctx.d_DDTR_output,
                     ctx.dm_low.data(),
                     ctx.dm_high.data(),
                     ctx.dm_step.data(),
                     ctx.tsamp,
                     ctx.m_analysis_strategy.candidate_algorithm(),
                     ctx.m_d_MSD_workarea,
                     ctx.m_d_SPDT_output_taps,
                     ctx.m_d_MSD_interpolated,
                     ctx.m_analysis_strategy.MSD_data_info(),
                     ctx.m_analysis_strategy.enable_msd_baseline_noise(),
                     dump_to_disk,
                     dump_to_user,
                     output);
    printf("Number of candidates: %zu\n", ctx.SPD_nCandidates);
    if(SPDT_no_error == false) {
      ctx.pipeline_error = PIPELINE_ERROR_SPDT_ERROR;
    }
  }
}

void range_end(aa_pipeline_context& ctx) {
  ctx.oldBin = ctx.inBin[ctx.current_range];
}

void advance(aa_pipeline_context& ctx) {
  printf("NOTICE: Pipeline ended run_pipeline_generic over chunk %d / %d and "
         "range %d / %d.\n",
         ctx.current_time_chunk,
         ctx.num_tchunks,
         ctx.current_range,
         ctx.nRanges);

  ++ctx.current_range;
  if(ctx.current_range >= ctx.nRanges) {
    ctx.inc          = ctx.inc + ctx.t_processed[0][ctx.current_time_chunk];
    ctx.tstart_local = (ctx.tsamp_original * ctx.inc);
    printf("\nNOTICE: INC:\t%ld\n", ctx.inc);
    ++ctx.current_time_chunk;
    ctx.current_range = 0;
  }
}

//---------------------------------------------------------------> After all
// chunks

void ddtr_finish(aa_pipeline_context& ctx) {
  ctx.m_timer.Stop();
  ctx.time_log.adding("Total", "total", ctx.m_timer.Elapsed());
  float time = ctx.m_timer.Elapsed() / 1000;
  printf("\n\n === OVERALL DEDISPERSION THROUGHPUT INCLUDING SYNCS AND DATA "
         "TRANSFERS ===\n");
  printf("\n(Performed Brute-Force Dedispersion: %g (GPU estimate)", time);
  printf("\nAmount of telescope time processed: %f", ctx.tstart_local);
  printf("\nNumber of samples processed: %ld", ctx.inc);
  printf("\nReal-time speedup factor: %lf\n", (ctx.tstart_local) / time);

  cleanup_DDTR(ctx);
  ctx.did_notify_of_finishing_component = true;
}

bool periodicity(aa_pipeline_context& ctx) {
  if(ctx.periodicity_did_run)
    return false;
  aa_gpu_timer timer;
  timer.Start();

  GPU_periodicity(ctx.m_periodicity_strategy,
                  ctx.m_output_buffer,
                  ctx.c_PSR_power_candidates,
                  ctx.c_PSR_interbin_candidates);

  // debug
  size_t nCandidates;
  nCandidates = ctx.c_PSR_power_candidates.nCandidates();
  printf("PSR DEBUG: Number of power candidates: %zu;\n", nCandidates);
  nCandidates = ctx.c_PSR_interbin_candidates.nCandidates();
  printf("PSR DEBUG: Number of interbin candidates: %zu;\n", nCandidates);

  timer.Stop();
  ctx.time_log.adding("Periodicity", "total", timer.Elapsed());
  ctx.time_log.adding("Total", "total", timer.Elapsed());

  ctx.periodicity_did_run = true;
  return true;
}

bool acceleration(aa_pipeline_context& ctx) {
  // Input needed for fdas is output_buffer.
  // Assumption: GPU memory is free and available.
  if(ctx.acceleration_did_run)
    return false;
  aa_gpu_timer timer;
  timer.Start();

  acceleration_fdas(ctx.m_ddtr_strategy.get_nRanges(),
                    ctx.m_ddtr_strategy.metadata().nsamples(),
                    ctx.max_ndms,
                    ctx.inc,
                    ctx.m_fdas_strategy.sigma_cutoff(),
                    ctx.m_output_buffer,
                    ctx.m_ddtr_strategy.ndms_data(),
                    ctx.inBin.data(),
                    ctx.dm_low.data(),
                    ctx.dm_high.data(),
                    ctx.dm_step.data(),
                    ctx.tsamp_original,
                    ctx.m_fdas_enable_custom_fft,
                    ctx.m_fdas_enable_inbin,
                    ctx.m_fdas_enable_norm,
                    ctx.m_fdas_strategy.sigma_constant(),
                    ctx.m_fdas_enable_output_ffdot_plan,
                    ctx.m_fdas_enable_output_list);

  timer.Stop();
  ctx.time_log.adding("FDAS", "total", timer.Elapsed());
  ctx.time_log.adding("Total", "total", timer.Elapsed());
  float time = timer.Elapsed() / 1000;
  printf("\n\n === OVERALL TDAS THROUGHPUT INCLUDING SYNCS AND DATA TRANSFERS "
         "===\n");

  printf("\nPerformed Acceleration Location: %lf (GPU estimate)", time);
  printf("\nAmount of telescope time processed: %f", ctx.tstart_local);
  printf("\nNumber of samples processed: %ld", ctx.inc);
  printf("\nReal-time speedup factor for FDAS: %lf\n",
         (ctx.tstart_local) / (time));
  ctx.acceleration_did_run = true;
  return true;
}

bool jerk_search(aa_pipeline_context& ctx) {
  aa_gpu_timer timer;
  timer.Start();

  jerk_search_from_ddtr_plan(ctx.m_output_buffer,
                             ctx.m_jerk_strategy,
                             ctx.dm_low.data(),
                             ctx.dm_step.data(),
                             ctx.m_ddtr_strategy.ndms_data(),
                             ctx.tsamp_original,
                             ctx.inBin.data(),
                             ctx.m_ddtr_strategy.get_nRanges());

  timer.Stop();
  ctx.time_log.adding("JERK", "total", timer.Elapsed());
  ctx.time_log.adding("Total", "total", timer.Elapsed());

  ctx.jerk_did_run = true;
  return true;
}

} // namespace aa_pipeline_stages
} // namespace astroaccelerate
