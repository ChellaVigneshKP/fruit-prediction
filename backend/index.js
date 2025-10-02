const express = require('express');
const bodyParser = require('body-parser');
const { Pool } = require('pg');
require('dotenv').config();
const cors = require('cors');
const { stringify } = require('csv-stringify/sync');

const app = express();
app.use(cors());
app.use(bodyParser.json());

const PORT = process.env.PORT || 6060;

// Create PostgreSQL pool
const pool = new Pool({
  connectionString: process.env.DB_URL,
  ssl: {
    rejectUnauthorized: false
  }
});

pool.on('connect', () => console.log('Connected to PostgreSQL DB Supabase'));

// Create table if it doesn't exist
async function initDb() {
  const query = `
    CREATE TABLE IF NOT EXISTS sensor_data (
      id SERIAL PRIMARY KEY,
      label TEXT,
      timestamp BIGINT,
      raw INTEGER,
      v_adc REAL,
      v_sensor REAL,
      Rs REAL,
      lux REAL,
      temperature REAL,
      humidity REAL,
      pressure REAL,
      altitude REAL,
      created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
    )
  `;
  await pool.query(query);
  console.log('Sensor table ready');
}

// ===== POST endpoint =====
app.post('/sensor', async (req, res) => {
  const { 
    label, 
    timestamp, 
    raw, 
    v_adc, 
    v_sensor, 
    Rs, 
    lux, 
    temperature, 
    humidity, 
    pressure, 
    altitude 
  } = req.body;

  // Log the incoming request for debugging
  console.log('Received sensor data:', req.body);

  try {
    const query = `
      INSERT INTO sensor_data 
        (label, timestamp, raw, v_adc, v_sensor, Rs, lux, temperature, humidity, pressure, altitude)
      VALUES 
        ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11)
    `;
    
    await pool.query(query, [
      label, 
      timestamp, 
      raw, 
      v_adc, 
      v_sensor, 
      Rs, 
      lux, 
      temperature, 
      humidity, 
      pressure, 
      altitude
    ]);
    
    res.json({ success: true, message: 'Data stored successfully' });
  } catch (err) {
    console.error('Database error:', err);
    res.status(500).json({ success: false, error: err.message });
  }
});

// GET endpoint to retrieve sensor data
app.get('/sensor-data', async (req, res) => {
  try {
    const query = `
      SELECT * FROM sensor_data 
      ORDER BY created_at DESC 
      LIMIT 100
    `;
    const result = await pool.query(query);
    res.json({ success: true, data: result.rows });
  } catch (err) {
    console.error('Error fetching data:', err);
    res.status(500).json({ success: false, error: err.message });
  }
});

// CSV Export endpoint
app.get('/export/csv', async (req, res) => {
  try {
    // Get optional query parameters for filtering
    const { startDate, endDate, limit = 1000 } = req.query;
    
    let query = `
      SELECT 
        id,
        label,
        timestamp,
        raw,
        v_adc,
        v_sensor,
        Rs,
        lux,
        temperature,
        humidity,
        pressure,
        altitude,
        created_at
      FROM sensor_data 
    `;
    
    let queryParams = [];
    let whereConditions = [];
    
    // Add date filters if provided
    if (startDate) {
      whereConditions.push(`created_at >= $${queryParams.length + 1}`);
      queryParams.push(startDate);
    }
    
    if (endDate) {
      whereConditions.push(`created_at <= $${queryParams.length + 1}`);
      queryParams.push(endDate);
    }
    
    if (whereConditions.length > 0) {
      query += ` WHERE ${whereConditions.join(' AND ')} `;
    }
    
    query += ` ORDER BY created_at DESC LIMIT $${queryParams.length + 1}`;
    queryParams.push(limit);
    
    const result = await pool.query(query, queryParams);
    
    // Convert to CSV
    const csvData = result.rows.map(row => ({
      ID: row.id,
      Label: row.label,
      Timestamp: row.timestamp,
      Raw: row.raw,
      'V_ADC': row.v_adc,
      'V_Sensor': row.v_sensor,
      'Resistance': row.rs,
      'Lux': row.lux,
      'Temperature (°C)': row.temperature,
      'Humidity (%)': row.humidity,
      'Pressure (hPa)': row.pressure,
      'Altitude (m)': row.altitude,
      'Created At': row.created_at
    }));
    
    const csv = stringify(csvData, {
      header: true,
      columns: [
        'ID', 'Label', 'Timestamp', 'Raw', 'V_ADC', 'V_Sensor', 'Resistance', 
        'Lux', 'Temperature (°C)', 'Humidity (%)', 'Pressure (hPa)', 'Altitude (m)', 'Created At'
      ]
    });
    
    // Set headers for file download
    const filename = `sensor_data_export_${new Date().toISOString().split('T')[0]}.csv`;
    
    res.setHeader('Content-Type', 'text/csv');
    res.setHeader('Content-Disposition', `attachment; filename="${filename}"`);
    res.setHeader('Cache-Control', 'no-cache');
    res.setHeader('Pragma', 'no-cache');
    
    res.send(csv);
    
  } catch (err) {
    console.error('Error generating CSV:', err);
    res.status(500).json({ success: false, error: err.message });
  }
});

// Simple test endpoint
app.get('/', (req, res) => res.send('Sensor backend is running'));

// Health check endpoint
app.get('/health', async (req, res) => {
  try {
    await pool.query('SELECT 1');
    res.json({ status: 'OK', database: 'Connected' });
  } catch (err) {
    res.status(500).json({ status: 'Error', database: 'Disconnected', error: err.message });
  }
});

// Start server after DB init
initDb().then(() => {
  app.listen(PORT, () => console.log(`Server running on port ${PORT}`));
}).catch(err => {
  console.error('Failed to initialize database:', err);
  process.exit(1);
});
