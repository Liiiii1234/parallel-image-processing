#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

// This function reads a PPM P3 image file and loads the pixel data into memory
unsigned char *read_ppm(const char *filename, int *width, int *height, int *max_color)
{
    FILE *file = fopen(filename, "r");
    if (!file){
        fprintf(stderr, "[Error] Cannot open file %s\n", filename);
        return NULL;
    }

    // Read ppm file magic number
    char magic[3];
    if (fscanf(file, "%2s", magic) != 1 || strcmp(magic, "P3") != 0){
        fprintf(stderr, "[Error] Not a P3 PPM file\n");
        fclose(file);
        return NULL;
    }

    // Read image width and height
    if (fscanf(file, "%d %d", width, height) != 2){
        fprintf(stderr, "[Error] Cannot read image dimensions\n");
        fclose(file);
        return NULL;
    }

    // Read maximum color value
    if (fscanf(file, "%d", max_color) != 1){
        fprintf(stderr, "[Error] Cannot read max color value\n");
        fclose(file);
        return NULL;
    }

    // Allocate memory for pixels
    int pixel_count = (*width) * (*height);
    unsigned char *pixels = (unsigned char *)malloc(pixel_count * 3 * sizeof(unsigned char));
    if (!pixels){
        fprintf(stderr, "[Error] Memory allocation failed\n");
        fclose(file);
        return NULL;
    }
    // Read pixels
    for (int i = 0; i < pixel_count; i++){
        int r, g, b;
        if (fscanf(file, "%d %d %d", &r, &g, &b) != 3){
            fprintf(stderr, "[Error] Cannot read pixel data at index %d\n", i);
            free(pixels);
            fclose(file);
            return NULL;
        }
        pixels[i * 3] = (unsigned char)r;
        pixels[i * 3 + 1] = (unsigned char)g;
        pixels[i * 3 + 2] = (unsigned char)b;
    }
    fclose(file);
    return pixels;
}

// This function writes the converted grayscale pixels to a PPM P3 file
int write_ppm(const char *filename, const unsigned char *pixels, int width, int height, int max_color){
    // Create and open the output file
    FILE *file = fopen(filename, "w");
    if (!file){
        fprintf(stderr, "[Error] Cannot create file %s\n", filename);
        return -1;
    }

    // Write PPM header
    fprintf(file, "P3\n");
    fprintf(file, "%d %d\n", width, height);
    fprintf(file, "%d\n", max_color);

    // Write pixels
    int pixel_count = width * height;
    for (int i = 0; i < pixel_count; i++){
        fprintf(file, "%d %d %d",
                pixels[i * 3],
                pixels[i * 3 + 1],
                pixels[i * 3 + 2]);    
        // Write 4 pixels per row to enhance readability
        if ((i + 1) % 4 == 0 || i == pixel_count - 1) {
            fprintf(file, "\n");
        } else {
            fprintf(file, " ");
        }
    }
    fclose(file);
    return 0;
}

// This function converts the RGB pixel array to grayscale values
void rgb2gray(unsigned char *pixels, int num_pixels){
    // Process each pixel
    for (int i = 0; i < num_pixels; i++){
        int index = i * 3;
        unsigned char r = pixels[index];
        unsigned char g = pixels[index + 1];
        unsigned char b = pixels[index + 2];

        // Calculate the average of the RGB values
        unsigned char gray = (unsigned char)((r + g + b) / 3);

        pixels[index] = gray;
        pixels[index + 1] = gray;
        pixels[index + 2] = gray;
    }
}

int main(int argc, char *argv[]){
    int rank, size;
    int width, height, max_color;
    int total_pixels_num;
    unsigned char *pixels = NULL;       
    unsigned char *local_pixels = NULL; 

    // Timing variables
    double rgb2gray_start, rgb2gray_end;  // Store total rgb2gray time
    double cal_start, cal_end;            // Store pure computation time
    double total_start, total_end;        // Store total program time including I/O
    double local_rgb2gray_time, max_local_rgb2gray_time, local_cal_time, max_local_cal_time;

    MPI_Init(NULL, NULL);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    // Rank 0 handles the file input
    if (rank == 0){
        // Start timing total runtime including I/O
        total_start = MPI_Wtime();
        printf("Number of processes: %d\n", size);
        
        // Read input ppm image
        pixels = read_ppm("im.ppm", &width, &height, &max_color);
        if (!pixels){
            fprintf(stderr, "Failed to read input image\n");
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
        printf("---Successfully read image: im.ppm---\n");
    }
    
    rgb2gray_start = MPI_Wtime();

    if (rank == 0){
        total_pixels_num = (int)width * height;
    }
    
    // Broadcast total number of pixels to all processes
    MPI_Bcast(&total_pixels_num, 1, MPI_INT, 0, MPI_COMM_WORLD);

    // Calculate how many pixels each process needs to handle
    int base_pixels_num = total_pixels_num / size;
    int remaining_pixels_num = total_pixels_num % size;
    // Distribute remainder pixels evenly among the first few ranks
    int local_pixels_num = base_pixels_num + (rank < remaining_pixels_num ? 1 : 0);


    // Calculate the data size of each process
    int local_data_size = local_pixels_num * 3;
    // Allocate memory for the local pixel buffer
    local_pixels = (unsigned char *)malloc(local_data_size * sizeof(unsigned char));
    if (!local_pixels){
        fprintf(stderr, "[Error] Memory allocation failed in process %d\n", rank);
        MPI_Abort(MPI_COMM_WORLD, 1);
    }

    // Prepare arrays for MPI_Scatterv 
    int *send_counts = NULL;      // Store number of elements to send to each process
    int *displacements = NULL;    // Store displacements for each process
    if (rank == 0){
        send_counts = (int *)malloc(size * sizeof(int));
        displacements = (int *)malloc(size * sizeof(int));

        int current_displacement = 0;
        for (int i = 0; i < size; i++){
            int i_pixels_num = base_pixels_num + (i < remaining_pixels_num ? 1 : 0);
            
            send_counts[i] = i_pixels_num * 3;
            displacements[i] = current_displacement;
            current_displacement += send_counts[i];
        }
    }

    // Distribute pixels data to all processes using MPI_Scatterv to handle uneven distribution
    MPI_Scatterv(pixels, send_counts, displacements, MPI_UNSIGNED_CHAR, local_pixels, 
                    local_data_size, MPI_UNSIGNED_CHAR, 0, MPI_COMM_WORLD);
    MPI_Barrier(MPI_COMM_WORLD); 

    cal_start = MPI_Wtime();
    // Perform grayscale conversion on local pixels
    rgb2gray(local_pixels, local_pixels_num);
    cal_end = MPI_Wtime();

    // Gather converted grayscale pixel data back to Rank 0 using MPI_Gatherv to handle uneven distribution
    MPI_Gatherv(local_pixels, local_data_size, MPI_UNSIGNED_CHAR, pixels, 
                send_counts, displacements, MPI_UNSIGNED_CHAR, 0, MPI_COMM_WORLD);

    rgb2gray_end = MPI_Wtime();

    // Get the maximum grayscale conversion time and computation time among all processes
    local_rgb2gray_time = rgb2gray_end - rgb2gray_start;
    local_cal_time = cal_end - cal_start;
    MPI_Reduce(&local_rgb2gray_time, &max_local_rgb2gray_time, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    MPI_Reduce(&local_cal_time, &max_local_cal_time, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
    
    // Rank 0 handles the file output
    if (rank == 0){
        printf("Total runtime of RGB to grayscale conversion:\t\t\t\t %e seconds\n", max_local_rgb2gray_time);
        printf("Computation time of grayscale conversion excluding communication:\t %e seconds\n", max_local_cal_time);

        // Write output PPM image
        if (write_ppm("im-gray.ppm", pixels, width, height, max_color) != 0){
            fprintf(stderr, "Failed to write output image\n");
            free(pixels);
            free(send_counts);
            free(displacements);
            MPI_Finalize();
            return 1;
        }
        printf("---Successfully created grayscale image: im-gray.ppm---\n");
        // End timing total runtime including I/O
        total_end = MPI_Wtime();
        printf("Total runtime of this program including I/O:\t\t\t\t %e seconds\n", total_end - total_start);
        // Free allocated memory
        free(pixels);
        free(send_counts);
        free(displacements);
    }

    free(local_pixels);
    MPI_Finalize();
    return 0;
}