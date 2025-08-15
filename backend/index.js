const express = require('express');
const bodyParser = require('body-parser');
const { Pool } = require('pg');
require('dotenv').config();
const cors = require('cors');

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

pool.on('connect', () => console.log('Connected to PostgreSQL DB'));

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
      Rs REAL
    )
  `;
  await pool.query(query);
  console.log('Sensor table ready');
}

// ===== POST endpoint =====
app.post('/sensor', async (req, res) => {
  const { label, timestamp, raw, v_adc, v_sensor, Rs } = req.body;

  try {
    const query = `
      INSERT INTO sensor_data (label, timestamp, raw, v_adc, v_sensor, Rs)
      VALUES ($1, $2, $3, $4, $5, $6)
    `;
    await pool.query(query, [label, timestamp, raw, v_adc, v_sensor, Rs]);
    res.json({ success: true });
  } catch (err) {
    console.error(err);
    res.status(500).json({ success: false, error: err.message });
  }
});

// Simple test endpoint
app.get('/', (req, res) => res.send('Sensor backend is running'));

// Start server after DB init
initDb().then(() => {
  app.listen(PORT, () => console.log(`Server running on port ${PORT}`));
});
