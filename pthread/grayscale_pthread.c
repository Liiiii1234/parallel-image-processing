#include <stdio.h>     
#include <stdlib.h>     
#include <string.h>     
#include <sys/time.h>  
#include <pthread.h>    

// Macro to get current time in seconds
#define GET_TIME(now)                           \
    {                                           \
        struct timeval t;                       \
        gettimeofday(&t, NULL);                 \
        now = t.tv_sec + t.tv_usec / 1000000.0; \
    }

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


// Define a structure to contain the thread arguments
typedef struct
{
    unsigned char *local_pixels_start_ptr;  // Pointer to the start of local pixels
    int local_pixels_num;                   // Number of local pixels in this thread
} thread_args_t;

// This function converts the RGB pixel array to grayscale values
void *rgb2gray(void *arg)
{
    thread_args_t *args = (thread_args_t *)arg;
    // Get pixels pointer and number of pixels from arguments
    unsigned char *start_ptr = args->local_pixels_start_ptr;
    int pixels_num = args->local_pixels_num;

    // Process each pixel
    for (int i = 0; i < pixels_num; i++){
        int index = i * 3;
        unsigned char r = start_ptr[index];
        unsigned char g = start_ptr[index + 1];
        unsigned char b = start_ptr[index + 2];
        // Calculate the average of the RGB values
        unsigned char gray = (unsigned char)((r + g + b) / 3);

        start_ptr[index] = gray;
        start_ptr[index + 1] = gray;
        start_ptr[index + 2] = gray;
    }
    return NULL;
}


int main(int argc, char *argv[])
{
    int width, height, max_color;
    // Timing variables
    double total_start, total_end;        // Store total program time including I/O
    double rgb2gray_start, rgb2gray_end;  // Store total rgb2gray time

    GET_TIME(total_start);
    // Validate command line arguments
    if (argc < 2){
        fprintf(stderr, "[Error] Thread number is required\n");
        return 1;
    }

    // Parse number of threads from command line
    int threads_num = strtol(argv[1], NULL, 10);

    if (threads_num <= 0){
        fprintf(stderr, "[Error] Thread number must be a positive integer\n");
        return 1;
    }

    printf("Number of threads: %d\n", threads_num);

    // Read input PPM image
    unsigned char *pixels = read_ppm("im.ppm", &width, &height, &max_color);
    if (!pixels){
        fprintf(stderr, "Failed to read input image\n");
        return 1;
    }
    printf("---Successfully read image: im.ppm---\n");

    GET_TIME(rgb2gray_start);

    int total_pixels_num = width * height;
    // Adjust thread count if more threads than pixels
    if (threads_num > total_pixels_num) threads_num = total_pixels_num;

    // Allocate memory for thread handles and arguments
    pthread_t *thread_handles = malloc(sizeof(pthread_t) * threads_num);
    thread_args_t *args = malloc(sizeof(thread_args_t) * threads_num);
    if (thread_handles == NULL || args == NULL){
        fprintf(stderr, "[Error] Failed to allocate memory for threads\n");
        free(pixels);
        return 1;
    }
    
    int base_pixels_num = total_pixels_num / threads_num;  
    int remaining_pixels_num = total_pixels_num % threads_num;  
    unsigned char *cur_ptr = pixels;  // Pointer to track current position in pixels

    // Create and launch threads
    for (int i = 0; i < threads_num; i++){
        // Calculate how many pixels this thread needs to handle
        int local_pixels_num = base_pixels_num + (i < remaining_pixels_num ? 1 : 0);

        // Set thread arguments
        args[i].local_pixels_start_ptr = cur_ptr;    // Start pointer for this thread
        args[i].local_pixels_num = local_pixels_num; // Number of pixels to process

        // Create thread
        pthread_create(&thread_handles[i], NULL, rgb2gray, &args[i]);

        // Move pointer to next thread's starting position
        cur_ptr += local_pixels_num * 3;  
    }

    // Wait for all threads to complete
    for (int t = 0; t < threads_num; t++){
        pthread_join(thread_handles[t], NULL);
    }


    GET_TIME(rgb2gray_end);
    printf("Runtime of RGB to Grayscale conversion:\t\t\t %e seconds\n", rgb2gray_end - rgb2gray_start);

    // Write output PPM image
    if (write_ppm("im-gray.ppm", pixels, width, height, max_color) != 0){
        fprintf(stderr, "Failed to write output image\n");
        free(pixels);
        free(thread_handles);
        free(args);
        return 1;
    }
    printf("---Successfully created grayscale image: im-gray.ppm---\n");

    GET_TIME(total_end);
    printf("Total runtime of this program including I/O: \t\t%e seconds\n",
           total_end - total_start);

    // Free allocated memory
    free(pixels);
    free(thread_handles);
    free(args);

    return 0;
}