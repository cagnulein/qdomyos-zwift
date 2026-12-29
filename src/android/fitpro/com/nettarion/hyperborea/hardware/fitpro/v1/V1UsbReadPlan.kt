package com.nettarion.hyperborea.hardware.fitpro.v1

/**
 * USB V1 replies are raw FitPro frames: four header bytes, field data, checksum.
 * HID bulk transfers are capped at 64 bytes, so oversized single polls truncate and
 * misalign later field offsets (bikes in #5975; treadmills in #6162 / C1650).
 */
internal fun usbReadBatches(
    fields: Set<V1DataField>,
    controls: Set<V1DataField>,
): List<Set<V1DataField>> {
    // Keep control readback small and separate from telemetry, including after a write.
    val controlBatch = fields.intersect(controls)
    val batches = mutableListOf<Set<V1DataField>>()
    if (controlBatch.isNotEmpty()) batches.add(controlBatch)
    var batch = linkedSetOf<V1DataField>()
    var responseBytes = 5
    for (field in (fields - controlBatch).sortedBy { it.fieldIndex }) {
        require(field.sizeBytes <= 59) { "Field cannot fit a USB reply: $field" }
        if (responseBytes + field.sizeBytes > 64) {
            batches.add(batch)
            batch = linkedSetOf()
            responseBytes = 5
        }
        batch.add(field)
        responseBytes += field.sizeBytes
    }
    if (batch.isNotEmpty()) batches.add(batch)
    return batches
}

/** Bike control readback: resistance / gear / ERG flag / workout mode. */
internal val bikeUsbControlFields: Set<V1DataField> = setOf(
    V1DataField.RESISTANCE, V1DataField.GEAR,
    V1DataField.IS_CONSTANT_WATTS_MODE, V1DataField.WORKOUT_MODE,
)

/** Treadmill control readback: speed / incline setpoints and workout mode. */
internal val treadmillUsbControlFields: Set<V1DataField> = setOf(
    V1DataField.KPH, V1DataField.GRADE, V1DataField.WORKOUT_MODE,
)

internal fun bikeUsbReadBatches(fields: Set<V1DataField>): List<Set<V1DataField>> =
    usbReadBatches(fields, bikeUsbControlFields)

internal fun treadmillUsbReadBatches(fields: Set<V1DataField>): List<Set<V1DataField>> =
    usbReadBatches(fields, treadmillUsbControlFields)
