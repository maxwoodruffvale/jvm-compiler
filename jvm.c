#include "jvm.h"

#include <assert.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "heap.h"
#include "read_class.h"

/** The name of the method to invoke to run the class file */
const char MAIN_METHOD[] = "main";
/**
 * The "descriptor" string for main(). The descriptor encodes main()'s signature,
 * i.e. main() takes a String[] and returns void.
 * If you're interested, the descriptor string is explained at
 * https://docs.oracle.com/javase/specs/jvms/se12/html/jvms-4.html#jvms-4.3.2.
 */
const char MAIN_DESCRIPTOR[] = "([Ljava/lang/String;)V";

/**
 * Represents the return value of a Java method: either void or an int or a reference.
 * For simplification, we represent a reference as an index into a heap-allocated array.
 * (In a real JVM, methods could also return object references or other primitives.)
 */
typedef struct {
    /** Whether this returned value is an int */
    bool has_value;
    /** The returned value (only valid if `has_value` is true) */
    int32_t value;
} optional_value_t;

typedef struct {
    int32_t *data;
    int32_t size;
    int32_t capacity;
} stack_t;

/**
 * Initializes an empty stack
 * 
 * @param max_size the maximum size of the stack
 */
stack_t *stack_init(u2 max_size) {
    stack_t *stack = malloc(sizeof(stack_t));
    assert(stack != NULL);
    stack->data = malloc(sizeof(int32_t) * max_size);
    assert(stack->data != NULL);
    stack->size = 0;
    stack->capacity = max_size;
    return stack;
}

/**
 * Pushes to the top of a stack.
 * 
 * @param stack the stack to push to
 * @param value the value to be pushed onto the stack
 */
void stack_push(stack_t* stack, int32_t value) {
    assert(stack->size < stack->capacity);
    stack->data[stack->size] = value;
    stack->size++;
}

/**
 * Pops from the top of the stack.
 * 
 * @param stack the stack to pop from
 */
int32_t stack_pop(stack_t* stack) {
    assert(stack->size > 0);
    stack->size--;
    return (int32_t) stack->data[stack->size];
}

/**
 * Frees a stack.
 * 
 * @param the stack to free
 */
void stack_free(stack_t* stack) {
    free(stack->data);
    free(stack);
}

/**
 * Runs a method's instructions until the method returns.
 *
 * @param method the method to run
 * @param locals the array of local variables, including the method parameters.
 *   Except for parameters, the locals are uninitialized.
 * @param class the class file the method belongs to
 * @param heap an array of heap-allocated pointers, useful for references
 * @return an optional int containing the method's return value
 */
optional_value_t execute(method_t *method, int32_t *locals, class_file_t *class,
                         heap_t *heap) {
    stack_t* stack = stack_init(method->code.max_stack);
    size_t pc = 0;
    bool ret = false;
    int32_t a;
    int32_t b;
    uint32_t u_a;
    optional_value_t result = {.has_value = false};
    u1* Opcodes =  method->code.code;
    while (pc < method->code.code_length && !ret) {
        switch (Opcodes[pc]) {
            case i_bipush:
                stack_push(stack, (int8_t) Opcodes[pc + 1]);
                pc += 2;
                break;
            case i_iadd:
                stack_push(stack, (int32_t) stack_pop(stack) + stack_pop(stack));
                pc++;
                break;
            case i_return:
                ret = true;
                break;
            case i_getstatic:
                pc += 3;
                break;
            case i_invokevirtual:
                printf("%d\n", stack_pop(stack));
                pc += 3;
                break;
            case i_iconst_m1 ... i_iconst_5:
                stack_push(stack, Opcodes[pc] - 3);
                pc++;
                break;
            case i_sipush:
                stack_push(stack, (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2]);
                pc += 3;
                break;
            case i_isub:
                b = stack_pop(stack);
                a = stack_pop(stack);
                stack_push(stack, a - b);
                pc++;
                break;
            case i_imul:
                b = stack_pop(stack);
                a = stack_pop(stack);
                stack_push(stack, a * b);
                pc++;
                break;
            case i_idiv:
                b = stack_pop(stack);
                a = stack_pop(stack);
                stack_push(stack, a / b);
                pc++;
                break;
            case i_irem:
                b = stack_pop(stack);
                a = stack_pop(stack);
                stack_push(stack, a % b);
                pc++;
                break;
            case i_ineg:
                a = stack_pop(stack);
                stack_push(stack, -1 * a);
                pc++;
                break;
            case i_ishl:
                b = stack_pop(stack);
                a = stack_pop(stack);
                stack_push(stack, a << b);
                pc++;
                break;
            case i_ishr:
                b = stack_pop(stack);
                a = stack_pop(stack);
                stack_push(stack, a >> b);
                pc++;
                break;
            case i_iushr:
                b = stack_pop(stack);
                u_a = stack_pop(stack);
                stack_push(stack, u_a >> b);
                pc++;
                break;
            case i_iand:
                b = stack_pop(stack);
                a = stack_pop(stack);
                stack_push(stack, a & b);
                pc++;
                break;
            case i_ior:
                b = stack_pop(stack);
                a = stack_pop(stack);
                stack_push(stack, a | b);
                pc++;
                break;
            case i_ixor:
                b = stack_pop(stack);
                a = stack_pop(stack);
                stack_push(stack, a ^ b);
                pc++;
                break;
            case i_iload:
                stack_push(stack, locals[Opcodes[pc + 1]]);
                pc += 2;
                break;
            case i_istore:
                locals[Opcodes[pc + 1]] = stack_pop(stack);
                pc += 2;
                break;
            case i_iinc:
                locals[Opcodes[pc + 1]] += (int8_t) Opcodes[pc + 2];
                pc += 3;
                break;
            case i_iload_0 ... i_iload_3:
                stack_push(stack, locals[Opcodes[pc] - i_iload_0]);
                pc ++;
                break;
            case i_istore_0 ... i_istore_3:
                locals[Opcodes[pc] - i_istore_0] = stack_pop(stack);
                pc++;
                break;
            case i_ldc:
                stack_push(stack, 
                    ((CONSTANT_Integer_info *) class->constant_pool[
                        Opcodes[pc + 1] - 1
                    ].info)
                    ->bytes);
                pc += 2;
                break;
            case i_ifeq:
                if (stack_pop(stack) == 0) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_ifne:
                if (stack_pop(stack) != 0) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_iflt:
                if (stack_pop(stack) < 0) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_ifge:
                if (stack_pop(stack) >= 0) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_ifgt:
                if (stack_pop(stack) > 0) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_ifle:
                if (stack_pop(stack) <= 0) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_if_icmpeq:
                a = stack_pop(stack);
                b = stack_pop(stack);
                if (a == b) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_if_icmpne:
                a = stack_pop(stack);
                b = stack_pop(stack);
                if (a != b) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_if_icmplt:
                b = stack_pop(stack);
                a = stack_pop(stack);
                if (a < b) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_if_icmpge:
                b = stack_pop(stack);
                a = stack_pop(stack);
                if (a >= b) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_if_icmpgt:
                b = stack_pop(stack);
                a = stack_pop(stack);
                if (a > b) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_if_icmple:
                b = stack_pop(stack);
                a = stack_pop(stack);
                if (a <= b) {
                    pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                } else {
                    pc += 3;
                }
                break;
            case i_goto:
                pc += (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                break;
            case i_ireturn:
                ret = true;
                result.has_value = true;
                result.value = stack_pop(stack);
                break;
            case i_invokestatic: {
                uint16_t idx = (int16_t) (Opcodes[pc + 1] << 8) | Opcodes[pc + 2];
                method_t *callee_method = find_method_from_index(idx, class);
                int32_t *callee_locals = calloc(callee_method->code.max_locals, sizeof(int32_t));
                assert(callee_locals != NULL);
                for (int i = get_number_of_parameters(callee_method) - 1; i >= 0; i--) {
                    callee_locals[i] = stack_pop(stack);
                }
                optional_value_t callee_method_result = execute(callee_method, callee_locals, class, heap);
                if (callee_method_result.has_value) {
                    stack_push(stack, callee_method_result.value);
                }
                free(callee_locals);
                pc += 3;
                break;
            }
            case i_nop:
                pc++;
                break;
            case i_dup:
                a = stack_pop(stack);
                stack_push(stack, a);
                stack_push(stack, a);
                pc++;
                break;
            case i_newarray:
                a = stack_pop(stack);
                int32_t* arr = calloc(a + 1, sizeof(int32_t));
                assert(arr != NULL);
                arr[0] = a;
                int32_t reference = heap_add(heap, arr);
                stack_push(stack, reference);
                pc ++;
                break;
            case i_arraylength:
                a = stack_pop(stack);
                int32_t *arr1 = heap_get(heap, a);
                stack_push(stack, arr1[0]);
                pc++;
                break;
            case i_areturn:
                ret = true;
                result.has_value = true;
                result.value = stack_pop(stack);
                pc++;
                break;
            case i_iastore:
                a = stack_pop(stack);
                b = stack_pop(stack);
                int32_t *arr2 = heap_get(heap, stack_pop(stack));
                arr2[b+1] = a;
                pc++;
                break;
            case i_iaload:
                a = stack_pop(stack);
                int32_t *arr3 = heap_get(heap, stack_pop(stack));
                stack_push(stack, arr3[a+1]);
                pc++;
                break;
            case i_aload:
                stack_push(stack, locals[Opcodes[pc + 1]]);
                pc += 2;
                break;
            case i_astore:
                locals[Opcodes[pc + 1]] = stack_pop(stack);
                pc += 2;
                break;
            case i_aload_0 ... i_aload_3:
                stack_push(stack, locals[Opcodes[pc] - i_aload_0]);
                pc++;
                break;
            case i_astore_0 ... i_astore_3:
                locals[Opcodes[pc] - i_astore_0] = stack_pop(stack);
                pc++;
                break;
            default:
                pc++;
                break;
        }
    }
    stack_free(stack);
    return result;
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "USAGE: %s <class file>\n", argv[0]);
        return 1;
    }

    // Open the class file for reading
    FILE *class_file = fopen(argv[1], "r");
    assert(class_file != NULL && "Failed to open file");

    // Parse the class file
    class_file_t *class = get_class(class_file);
    int error = fclose(class_file);
    assert(error == 0 && "Failed to close file");

    // The heap array is initially allocated to hold zero elements.
    heap_t *heap = heap_init();

    // Execute the main method
    method_t *main_method = find_method(MAIN_METHOD, MAIN_DESCRIPTOR, class);
    assert(main_method != NULL && "Missing main() method");
    /* In a real JVM, locals[0] would contain a reference to String[] args.
     * But since TeenyJVM doesn't support Objects, we leave it uninitialized. */
    int32_t locals[main_method->code.max_locals];
    // Initialize all local variables to 0
    memset(locals, 0, sizeof(locals));
    optional_value_t result = execute(main_method, locals, class, heap);
    assert(!result.has_value && "main() should return void");

    // Free the internal data structures
    free_class(class);

    // Free the heap
    heap_free(heap);
}
