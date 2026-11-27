-- ==============================================================================
-- CBGPU 3D Printing: Atomic Print Failure & Requeue RPC
-- ==============================================================================
-- When a 3D print fails (e.g. bed adhesion loss, nozzle clog, layer shift),
-- this function atomically resets the print job back to 'accepted' queue status
-- and releases the printer back to 'idle' status in a single database transaction.
-- ==============================================================================

CREATE OR REPLACE FUNCTION fail_print_job(
    p_job_id UUID,
    p_printer_id INT DEFAULT NULL
)
RETURNS JSONB
LANGUAGE plpgsql
SECURITY DEFINER
AS $$
DECLARE
    v_actual_printer_id INT;
    v_job_status TEXT;
BEGIN
    -- 1. Fetch current job info and verify
    SELECT printer_id, status INTO v_actual_printer_id, v_job_status
    FROM print_jobs
    WHERE id = p_job_id;

    IF NOT FOUND THEN
        RAISE EXCEPTION 'Print job with id % not found', p_job_id;
    END IF;

    -- Use provided printer id or fallback to actual printer id from job
    IF p_printer_id IS NOT NULL AND p_printer_id > 0 THEN
        v_actual_printer_id := p_printer_id;
    END IF;

    -- 2. Reset the print job back to 'accepted'
    UPDATE print_jobs
    SET
        status = 'accepted',
        printer_id = NULL,
        started_at = NULL,
        estimated_end_at = NULL
    WHERE id = p_job_id;

    -- 3. If there is an associated printer, release it to 'idle'
    IF v_actual_printer_id IS NOT NULL AND v_actual_printer_id > 0 THEN
        UPDATE printers
        SET
            status = 'idle',
            current_job_id = NULL,
            started_at = NULL,
            estimated_end_at = NULL
        WHERE id = v_actual_printer_id;
    END IF;

    RETURN jsonb_build_object(
        'success', true,
        'job_id', p_job_id,
        'printer_id', v_actual_printer_id,
        'status', 'accepted'
    );
END;
$$;
