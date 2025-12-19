import pandas as pd
import numpy as np
from sklearn.model_selection import train_test_split
from sklearn.ensemble import RandomForestClassifier
from sklearn.metrics import accuracy_score, classification_report
import joblib
import os

def generate_expanded_dataset(n_samples=10000):
    """Generate expanded synthetic health dataset"""
    
    np.random.seed(42)
    
    data = {
        'hr': np.random.randint(40, 150, n_samples),
        'spo2': np.random.uniform(85, 100, n_samples),
        'body_temp': np.random.uniform(35, 40, n_samples),
        'position': np.random.randint(0, 4, n_samples),
        'env_temp': np.random.uniform(15, 35, n_samples),
        'humidity': np.random.uniform(20, 90, n_samples),
        'aqi': np.random.randint(0, 200, n_samples),
    }
    
    df = pd.DataFrame(data)
    
    # Generate health labels based on thresholds
    health_status = []
    for _, row in df.iterrows():
        issues = 0
        if row['hr'] < 50 or row['hr'] > 130:
            issues += 1
        if row['spo2'] < 92:
            issues += 1
        if row['body_temp'] > 37.5 or row['body_temp'] < 36:
            issues += 1
        if row['aqi'] > 150:
            issues += 1
        
        health_status.append(1 if issues >= 2 else 0)
    
    df['health_status'] = health_status
    
    return df

def train_model(df):
    """Train RandomForest model"""
    
    X = df[['hr', 'spo2', 'body_temp', 'position', 'env_temp', 'humidity', 'aqi']]
    y = df['health_status']
    
    X_train, X_test, y_train, y_test = train_test_split(X, y, test_size=0.2, random_state=42)
    
    model = RandomForestClassifier(n_estimators=100, random_state=42, max_depth=10)
    model.fit(X_train, y_train)
    
    y_pred = model.predict(X_test)
    accuracy = accuracy_score(y_test, y_pred)
    
    print(f"Model Accuracy: {accuracy:.4f}")
    print("\nClassification Report:")
    print(classification_report(y_test, y_pred))
    
    return model

def main():
    print("\n" + "=" * 60)
    print("  GENERATING EXPANDED HEALTH DATASET")
    print("=" * 60)
    
    # Generate dataset
    print("\nGenerating 10,000 synthetic samples...")
    df = generate_expanded_dataset(n_samples=10000)
    print(f"Dataset shape: {df.shape}")
    print(f"Healthy: {(df['health_status']==0).sum()}, Unhealthy: {(df['health_status']==1).sum()}")
    
    # Save dataset
    output_dir = os.path.join(os.path.dirname(__file__), "ml_output")
    os.makedirs(output_dir, exist_ok=True)
    
    csv_path = os.path.join(output_dir, "expanded_health_dataset.csv")
    df.to_csv(csv_path, index=False)
    print(f"\nDataset saved to: {csv_path}")
    
    # Train model
    print("\nTraining RandomForest model...")
    model = train_model(df)
    
    # Save model
    model_path = os.path.join(output_dir, "smart_jacket_model.pkl")
    joblib.dump(model, model_path)
    print(f"\nModel saved to: {model_path}")
    
    print("\n" + "=" * 60)
    print("  GENERATION COMPLETE")
    print("=" * 60 + "\n")

if __name__ == "__main__":
    main()
