# Parallel Image Processing with MPI and Pthreads

How much does parallelism help when each pixel takes just two additions and a division? This project compares three C implementations of RGB-to-grayscale conversion on PPM images. The serial version provides a baseline. Pthreads workers update one shared buffer, while MPI processes exchange pixel blocks with a root process.

In the recorded experiment, **16 threads reduced conversion time by a factor of about 4**. MPI also shortened the local pixel loop, but its full conversion stage took longer than the serial loop at every process count tested. [The timing boundaries](#what-the-timers-measure) matter when interpreting that difference.

## How the conversion works

Each pixel becomes `(gray, gray, gray)`, where `gray = (R + G + B) / 3` uses integer division. For example, `(1, 2, 4)` becomes `(2, 2, 2)`. The output retains the image dimensions and three PPM channels. Each pixel depends only on its own input values, so workers can process separate regions independently.

| Implementation | Work distribution | Coordination |
| --- | --- | --- |
| [Serial](serial/grayscale.c) | One loop updates an array of `Pixel` structures in place. | The program reads, converts and writes the image in sequence. |
| [Pthreads](pthread/grayscale_pthread.c) | Each thread gets a starting pointer and a pixel count in one shared RGB byte array. | Workers write to disjoint ranges without locks. The main thread calls `pthread_join` before writing the file. |
| [MPI](mpi/grayscale_mpi.c) | Rank 0 broadcasts the pixel count and distributes contiguous RGB blocks with `MPI_Scatterv`. | After a barrier, each rank converts its local buffer. `MPI_Gatherv` reassembles the image on rank 0 for output. |

Both parallel versions divide the **flattened pixel array** into contiguous blocks. With 11 pixels and 4 workers, the block sizes are 3, 3, 3 and 2. The first workers receive one extra pixel each until the remainder is exhausted. MPI counts and offsets are in bytes, so a three-pixel block occupies nine bytes.

## Build and run

Use a POSIX shell with Make and GCC. The threaded version requires POSIX threads. For MPI, install an MPI implementation such as Open MPI or MPICH that provides `mpicc` and `mpiexec`. Each implementation builds independently.

From the repository root, build the versions you want to try.

```sh
make -C serial
make -C pthread
make -C mpi
```

All three programs read **`im.ppm` in the current working directory** and overwrite **`im-gray.ppm`** there. For a common input, use a comment-free ASCII PPM (`P3`) with 8-bit samples and a maximum value of 255. The serial version also accepts binary `P6` with 8-bit samples.

### Five-pixel example

The original benchmark image is not included. Run this example from the repository root in a fresh checkout. It creates a small input in a separate directory and keeps each output under a distinct name.

```sh
mkdir -p demo
cd demo
cat > im.ppm <<'PPM'
P3
5 1
255
255 0 0   12 60 90   1 2 4   255 255 255   0 0 0
PPM

../serial/grayscale && mv im-gray.ppm serial.ppm
../pthread/grayscale_pthread 2 && mv im-gray.ppm pthread.ppm
mpiexec -n 2 ../mpi/grayscale_mpi && mv im-gray.ppm mpi.ppm
```

The five expected gray values are **85, 54, 2, 255 and 0**, each repeated across all three channels. The writers wrap lines differently. Run this check inside `demo/` to compare the pixel values on one line per output.

```sh
for file in serial.ppm pthread.ppm mpi.ppm; do
    [ -f "$file" ] || continue
    printf '%s  ' "$file"
    awk 'NR > 3 { for (i = 1; i <= NF; i++) printf "%s ", $i } END { print "" }' "$file"
done
```

For larger inputs, replace `im.ppm` and rerun the executables. The Pthreads executable takes a positive thread count and caps it at the number of pixels. Set the MPI process count through the launcher.

## Performance

The original experiment compared 1, 2, 4, 8 and 16 workers against the serial conversion loop. The plots below preserve the recorded results. The original input, hardware configuration and per-run timing logs are unavailable, so the figures describe that experiment only. The five-pixel example checks correctness and is too small for timing comparisons.

![Conversion time on a logarithmic scale. Pthreads and the MPI pixel loop get faster, while the full MPI interval rises sharply at two processes.](results/runtime.png)

### What the timers measure

| Timer | Measured interval |
| --- | --- |
| Serial | Only the call to `rgb_to_grayscale`, timed with `gettimeofday`. |
| Pthreads | Work partitioning, thread setup, conversion and all joins, timed with `gettimeofday`. |
| MPI, compute only | The local `rgb2gray` call after the barrier, timed with `MPI_Wtime`. Rank 0 reports the maximum duration across ranks. |
| MPI, full conversion | From before the pixel-count broadcast through the gather, including allocation, data transfers and synchronization. Rank 0 reports the maximum duration across ranks. |

**MPI timing caveat.** Other ranks can start their full conversion timer while rank 0 is still reading the file. Waiting for rank 0 can therefore contribute to the reported interval. The gap between the two MPI curves includes more than communication time. Both parallel programs also print a separate runtime including file I/O.

### Speedup and efficiency

Speedup is the serial conversion time divided by the parallel conversion time. For MPI, the denominator uses the full conversion interval. Efficiency is speedup divided by the worker count.

| Speedup relative to serial | Parallel efficiency |
| --- | --- |
| ![Pthreads reaches about four times serial speed at 16 threads. MPI stays below one.](results/speedup.png) | ![Pthreads efficiency drops from about 0.64 at four threads to 0.25 at sixteen.](results/efficiency.png) |

Pthreads gained most of its speedup by eight threads. Doubling the count from 8 to 16 increased speedup from roughly 3.7× to 4.0×, with efficiency falling to about 25%. For MPI, the time spent outside the local loop outweighed the savings from parallel computation in this experiment.

For a new comparison, use the same large P3 image for all runs, check the output pixels first, and record the input dimensions, hardware, build flags and repeated timings. Keep conversion times separate from whole-program runtimes.

## Project structure

```text
parallel-image-processing/
├── serial/     # grayscale.c and Makefile
├── pthread/    # grayscale_pthread.c and Makefile
├── mpi/        # grayscale_mpi.c and Makefile
├── results/    # runtime.png, speedup.png and efficiency.png
└── README.md
```
